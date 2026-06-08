#include "sdk_project_config.h"
#include "clock_config.h"
#include "osif.h"
#include "peripherals_flexTimer_pwm_1.h"

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

#include "lcd_12864_library.h"

volatile int exit_code = 0;

extern spi_instance_t spi_pal_1_Instance;
extern spi_master_t LPSPI_0_MasterInitConfig0;

/* ================= OUTPUT CONFIG ================= */

#define BUZZER_PIN 5U
#define LED_PIN    10U

#define BUZZER_ON()  (PTD->PSOR = (1UL << BUZZER_PIN))
#define BUZZER_OFF() (PTD->PCOR = (1UL << BUZZER_PIN))

#define LED_ON()     (PTD->PSOR = (1UL << LED_PIN))
#define LED_OFF()    (PTD->PCOR = (1UL << LED_PIN))

/* ================= SERVO CONFIG ================= */

#define SERVO_FTM_INSTANCE INST_FLEXTIMER_PWM_1

#define SERVO1_CHANNEL 4U
#define SERVO2_CHANNEL 5U

#define SERVO_0_DEG_DUTY  1638U
#define SERVO_90_DEG_DUTY 3277U

#define SERVO_OPEN_TIME_MS 3000U

/* ================= CAN CONFIG ================= */

#define CAN_RX_MB 4U
#define CAN_ID_REG 0x15540000U

#define MAIN_LOOP_DELAY_MS 5U
#define CAN_LOST_TIMEOUT_MS 300U

#define SERVO_OPEN_COUNT (SERVO_OPEN_TIME_MS / MAIN_LOOP_DELAY_MS)

/* ================= SENSOR CONFIG ================= */

#define DIST_OPEN_THRESHOLD_CM 8U

/* ================= FIRE CONFIG ================= */

/*
 * Khi mất gas, vẫn giữ trạng thái báo cháy thêm 5 giây.
 */
#define FIRE_HOLD_TIME_MS 5000U

/* ================= LCD CONFIG ================= */

#define LCD_UPDATE_TIME_MS 500U
#define MEMBER_SWITCH_TIME_MS 1500U

#define PARKING_MAX_SLOT 4U

#define LCD_MODE_NORMAL 0U
#define LCD_MODE_FIRE   1U
#define LCD_MODE_MEMBER 2U

/* ================= STATUS CONFIG ================= */

#define STATUS_READY          0U
#define STATUS_ENTRY_OPEN     1U
#define STATUS_EXIT_OPEN      2U
#define STATUS_BOTH_OPEN      3U
#define STATUS_PARKING_FULL   4U
#define STATUS_NO_CAR_INSIDE  5U
#define STATUS_ENTRY_BUSY     6U
#define STATUS_EXIT_BUSY      7U

/* ================= CAN CMD CONFIG ================= */

/*
 * Bit 0: cảm biến cổng vào
 * Bit 1: cảm biến cổng ra
 * Bit 2: button cổng vào
 * Bit 3: button cổng ra
 * Bit 4: button đổi màn hình LCD thành viên
 */
#define CMD_SENSOR_ENTRY 0x01U
#define CMD_SENSOR_EXIT  0x02U
#define CMD_BUTTON_ENTRY 0x04U
#define CMD_BUTTON_EXIT  0x08U
#define CMD_LCD_MEMBER   0x10U

#define BUZZER_STEP_TIME_MS 150U

typedef struct
{
    const char *role;
    const char *name;
    const char *student_id;
} member_info_t;

static const member_info_t group_members[] =
{
    {"Leader", "HoangTrongKhanh", "SE201563"},
    {"Member", "NguyenTienThinh", "SE205101"},
    {"Member", "NguyenDangQuang", "SE201072"},
    {"Member", "NguyenTriPhat",   "SE205208"},
    {"Member", "HaAnhHuy",        "SE204702"}
};

#define MEMBER_COUNT 5U

static uint16_t servo1_open_counter = 0U;
static uint16_t servo2_open_counter = 0U;

static uint8_t parking_slot = PARKING_MAX_SLOT;

static uint8_t entry_ready = 1U;
static uint8_t exit_ready = 1U;

static uint8_t lcd_mode = 255U;
static uint8_t status_message = STATUS_READY;

/* ========================================================= */

void delay_ms(uint32_t ms)
{
    volatile uint32_t n = ms * 4000U;

    while (n--)
    {
        __asm("nop");
    }
}

/* ========================================================= */

void PORT_init(void)
{
    PCC->PCCn[PCC_PORTE_INDEX] |= PCC_PCCn_CGC_MASK;

    PORTE->PCR[4] = PORT_PCR_MUX(5U);
    PORTE->PCR[5] = PORT_PCR_MUX(5U);

    PCC->PCCn[PCC_PORTD_INDEX] |= PCC_PCCn_CGC_MASK;

    PORTD->PCR[BUZZER_PIN] = PORT_PCR_MUX(1U);
    PTD->PDDR |= (1UL << BUZZER_PIN);
    BUZZER_OFF();

    PORTD->PCR[LED_PIN] = PORT_PCR_MUX(1U);
    PTD->PDDR |= (1UL << LED_PIN);
    LED_OFF();
}

/* ========================================================= */

static uint8_t Distance_IsDetected(uint16_t distance_cm)
{
    if ((distance_cm > 0U) && (distance_cm < DIST_OPEN_THRESHOLD_CM))
    {
        return 1U;
    }

    return 0U;
}

/* ========================================================= */

/*
 * Khi có gas:
 * - Báo cháy ngay.
 * - Nạp lại thời gian giữ 5 giây.
 *
 * Khi hết gas:
 * - Vẫn giữ báo cháy cho đến khi hết 5 giây.
 */
static uint8_t Fire_Hold_Task(uint8_t gas_status)
{
    static uint16_t fire_hold_time_ms = 0U;
    static uint8_t fire_active = 0U;

    if (gas_status == 1U)
    {
        fire_active = 1U;
        fire_hold_time_ms = FIRE_HOLD_TIME_MS;
    }
    else
    {
        if (fire_hold_time_ms > 0U)
        {
            if (fire_hold_time_ms > MAIN_LOOP_DELAY_MS)
            {
                fire_hold_time_ms -= MAIN_LOOP_DELAY_MS;
            }
            else
            {
                fire_hold_time_ms = 0U;
            }

            fire_active = 1U;
        }
        else
        {
            fire_active = 0U;
        }
    }

    return fire_active;
}

/* ========================================================= */

void Buzzer_Alarm_Task(uint8_t fire_status)
{
    static uint8_t alarm_step = 0U;
    static uint16_t buzzer_time_ms = 0U;

    if (fire_status == 1U)
    {
        buzzer_time_ms += MAIN_LOOP_DELAY_MS;

        if (buzzer_time_ms >= BUZZER_STEP_TIME_MS)
        {
            buzzer_time_ms = 0U;

            alarm_step++;

            if (alarm_step >= 4U)
            {
                alarm_step = 0U;
            }
        }

        if ((alarm_step == 0U) || (alarm_step == 2U))
        {
            BUZZER_ON();
        }
        else
        {
            BUZZER_OFF();
        }
    }
    else
    {
        alarm_step = 0U;
        buzzer_time_ms = 0U;
        BUZZER_OFF();
    }
}

/* ========================================================= */

void LED_Task(uint8_t fire_status, uint8_t motion_status)
{
    if ((fire_status == 1U) || (motion_status == 1U))
    {
        LED_ON();
    }
    else
    {
        LED_OFF();
    }
}

/* ========================================================= */

static void LCD_PrintLine(uint8_t row, const char *text)
{
    LCD_SetCursor(row, 0U);
    LCD_Print("                ");

    LCD_SetCursor(row, 0U);
    LCD_Print(text);
}

/* ========================================================= */

static void LCD_PrintCenter(uint8_t row, const char *text)
{
    char line[17];

    uint8_t text_len = 0U;
    uint8_t copy_len = 0U;
    uint8_t left_space = 0U;
    uint8_t i = 0U;

    for (i = 0U; i < 16U; i++)
    {
        line[i] = ' ';
    }

    line[16] = '\0';

    while ((text[text_len] != '\0') && (text_len < 16U))
    {
        text_len++;
    }

    copy_len = text_len;

    if (copy_len < 16U)
    {
        left_space = (uint8_t)((16U - copy_len) / 2U);
    }
    else
    {
        left_space = 0U;
    }

    for (i = 0U; i < copy_len; i++)
    {
        line[left_space + i] = text[i];
    }

    LCD_SetCursor(row, 0U);
    LCD_Print(line);
}

/* ========================================================= */

static void LCD_ShowNormalScreen(uint8_t motion_status)
{
    char line[17];

    if (lcd_mode != LCD_MODE_NORMAL)
    {
        lcd_mode = LCD_MODE_NORMAL;
        LCD_Clear();
    }

    LCD_PrintLine(0U, "SMART PARKING   ");

    snprintf(line,
             sizeof(line),
             "%u spots left    ",
             (unsigned int)parking_slot);

    LCD_PrintLine(1U, line);

    LCD_PrintLine(2U, "Status: Normal  ");

    if ((servo1_open_counter > 0U) && (servo2_open_counter > 0U))
    {
        LCD_PrintLine(3U, "Both gates open ");
    }
    else if (servo1_open_counter > 0U)
    {
        LCD_PrintLine(3U, "Entry gate open ");
    }
    else if (servo2_open_counter > 0U)
    {
        LCD_PrintLine(3U, "Exit gate open  ");
    }
    else
    {
        switch (status_message)
        {
            case STATUS_PARKING_FULL:
                LCD_PrintLine(3U, "Parking full    ");
                break;

            case STATUS_NO_CAR_INSIDE:
                LCD_PrintLine(3U, "No car inside   ");
                break;

            case STATUS_ENTRY_BUSY:
                LCD_PrintLine(3U, "Entry busy      ");
                break;

            case STATUS_EXIT_BUSY:
                LCD_PrintLine(3U, "Exit busy       ");
                break;

            case STATUS_ENTRY_OPEN:
                LCD_PrintLine(3U, "Entry gate open ");
                break;

            case STATUS_EXIT_OPEN:
                LCD_PrintLine(3U, "Exit gate open  ");
                break;

            case STATUS_BOTH_OPEN:
                LCD_PrintLine(3U, "Both gates open ");
                break;

            case STATUS_READY:
            default:
                if (motion_status == 1U)
                {
                    LCD_PrintLine(3U, "Motion detected ");
                }
                else
                {
                    LCD_PrintLine(3U, "No motion detect");
                }
                break;
        }
    }
}

/* ========================================================= */

static void LCD_ShowFireScreen(void)
{
    if (lcd_mode != LCD_MODE_FIRE)
    {
        lcd_mode = LCD_MODE_FIRE;

        LCD_Clear();

        LCD_PrintLine(0U, "                ");
        LCD_PrintLine(1U, "      FIRE      ");
        LCD_PrintLine(2U, "      FIRE      ");
        LCD_PrintLine(3U, "                ");
    }
}

/* ========================================================= */

static uint8_t LCD_ShowMemberScreen(uint8_t reset)
{
    static uint8_t member_index = 0U;
    static uint8_t last_draw_index = 255U;
    static uint16_t member_time_ms = 0U;

    if ((reset == 1U) || (lcd_mode != LCD_MODE_MEMBER))
    {
        lcd_mode = LCD_MODE_MEMBER;
        LCD_Clear();

        member_index = 0U;
        last_draw_index = 255U;
        member_time_ms = 0U;
    }

    if (last_draw_index != member_index)
    {
        last_draw_index = member_index;

        LCD_PrintCenter(0U, "Group Member");
        LCD_PrintCenter(1U, group_members[member_index].role);
        LCD_PrintCenter(2U, group_members[member_index].name);
        LCD_PrintCenter(3U, group_members[member_index].student_id);
    }

    member_time_ms += MAIN_LOOP_DELAY_MS;

    if (member_time_ms >= MEMBER_SWITCH_TIME_MS)
    {
        member_time_ms = 0U;

        member_index++;

        if (member_index >= MEMBER_COUNT)
        {
            return 1U;
        }
    }

    return 0U;
}

/* ========================================================= */

static void Parking_Control_Task(uint8_t fire_status,
                                 uint8_t sensor_entry_now,
                                 uint8_t sensor_exit_now,
                                 uint8_t button_entry_now,
                                 uint8_t button_exit_now)
{
    uint8_t entry_request;
    uint8_t exit_request;

    uint8_t open_entry = 0U;
    uint8_t open_exit = 0U;

    uint8_t slot_before;

    if (fire_status == 1U)
    {
        status_message = STATUS_READY;
        return;
    }

    entry_request = ((sensor_entry_now == 1U) || (button_entry_now == 1U)) ? 1U : 0U;
    exit_request  = ((sensor_exit_now == 1U)  || (button_exit_now == 1U))  ? 1U : 0U;

    slot_before = parking_slot;

    if (entry_request == 0U)
    {
        entry_ready = 1U;
    }

    if (exit_request == 0U)
    {
        exit_ready = 1U;
    }

    /*
     * Cổng ra - Servo 2.
     * Button ra luôn mở được.
     * Cảm biến ra chỉ mở khi trong bãi có xe.
     */
    if (exit_request == 1U)
    {
        if (servo2_open_counter > 0U)
        {
            exit_ready = 0U;
        }
        else if (exit_ready == 1U)
        {
            if (button_exit_now == 1U)
            {
                open_exit = 1U;
            }
            else
            {
                if (slot_before >= PARKING_MAX_SLOT)
                {
                    status_message = STATUS_NO_CAR_INSIDE;
                }
                else
                {
                    open_exit = 1U;
                }
            }
        }
    }

    /*
     * Cổng vào - Servo 1.
     * Button vào luôn mở được.
     * Cảm biến vào chỉ mở khi còn chỗ đỗ.
     */
    if (entry_request == 1U)
    {
        if (servo1_open_counter > 0U)
        {
            entry_ready = 0U;
        }
        else if (entry_ready == 1U)
        {
            if (button_entry_now == 1U)
            {
                open_entry = 1U;
            }
            else
            {
                if (slot_before == 0U)
                {
                    status_message = STATUS_PARKING_FULL;
                }
                else
                {
                    open_entry = 1U;
                }
            }
        }
    }

    if (open_exit == 1U)
    {
        servo2_open_counter = SERVO_OPEN_COUNT;
        exit_ready = 0U;

        if (parking_slot < PARKING_MAX_SLOT)
        {
            parking_slot++;
        }
    }

    if (open_entry == 1U)
    {
        servo1_open_counter = SERVO_OPEN_COUNT;
        entry_ready = 0U;

        if (parking_slot > 0U)
        {
            parking_slot--;
        }
    }

    if ((servo1_open_counter > 0U) && (servo2_open_counter > 0U))
    {
        status_message = STATUS_BOTH_OPEN;
    }
    else if (servo1_open_counter > 0U)
    {
        status_message = STATUS_ENTRY_OPEN;
    }
    else if (servo2_open_counter > 0U)
    {
        status_message = STATUS_EXIT_OPEN;
    }
    else if ((entry_request == 0U) && (exit_request == 0U))
    {
        status_message = STATUS_READY;
    }
}

/* ========================================================= */

static void LCD_Task(uint8_t fire_status,
                     uint8_t motion_status,
                     uint8_t member_button_now)
{
    static uint16_t lcd_time_ms = 0U;

    static uint8_t member_show_active = 0U;
    static uint8_t last_member_button = 0U;

    uint8_t member_button_pressed = 0U;

    if ((member_button_now == 1U) && (last_member_button == 0U))
    {
        member_button_pressed = 1U;
    }

    last_member_button = member_button_now;

    /*
     * Báo cháy ưu tiên cao nhất.
     */
    if (fire_status == 1U)
    {
        lcd_time_ms = 0U;
        member_show_active = 0U;

        LCD_ShowFireScreen();
        return;
    }

    /*
     * Nhấn button PTD11 một lần:
     * chạy danh sách thành viên từ đầu đến cuối.
     */
    if ((member_button_pressed == 1U) && (member_show_active == 0U))
    {
        member_show_active = 1U;
        lcd_time_ms = 0U;

        (void)LCD_ShowMemberScreen(1U);
        return;
    }

    /*
     * Đang chạy danh sách thành viên.
     */
    if (member_show_active == 1U)
    {
        lcd_time_ms = 0U;

        if (LCD_ShowMemberScreen(0U) == 1U)
        {
            member_show_active = 0U;
            lcd_mode = 255U;

            LCD_ShowNormalScreen(motion_status);
        }

        return;
    }

    /*
     * Màn hình bình thường.
     */
    lcd_time_ms += MAIN_LOOP_DELAY_MS;

    if (lcd_time_ms < LCD_UPDATE_TIME_MS)
    {
        return;
    }

    lcd_time_ms = 0U;

    LCD_ShowNormalScreen(motion_status);
}

/* ========================================================= */

static void Servo_SetDuty(uint8_t channel, uint16_t duty)
{
    FTM_DRV_UpdatePwmChannel(SERVO_FTM_INSTANCE,
                             channel,
                             FTM_PWM_UPDATE_IN_DUTY_CYCLE,
                             duty,
                             0U,
                             true);
}

static void Servo1_Set0Deg(void)
{
    Servo_SetDuty(SERVO1_CHANNEL, SERVO_0_DEG_DUTY);
}

static void Servo1_Set90Deg(void)
{
    Servo_SetDuty(SERVO1_CHANNEL, SERVO_90_DEG_DUTY);
}

static void Servo2_Set0Deg(void)
{
    Servo_SetDuty(SERVO2_CHANNEL, SERVO_0_DEG_DUTY);
}

static void Servo2_Set90Deg(void)
{
    Servo_SetDuty(SERVO2_CHANNEL, SERVO_90_DEG_DUTY);
}

/* ========================================================= */

static void Servo_Task(uint8_t fire_status)
{
    if (fire_status == 1U)
    {
        servo1_open_counter = 0U;
        servo2_open_counter = 0U;

        Servo1_Set90Deg();
        Servo2_Set90Deg();

        return;
    }

    if (servo1_open_counter > 0U)
    {
        Servo1_Set90Deg();
        servo1_open_counter--;
    }
    else
    {
        Servo1_Set0Deg();
    }

    if (servo2_open_counter > 0U)
    {
        Servo2_Set90Deg();
        servo2_open_counter--;
    }
    else
    {
        Servo2_Set0Deg();
    }
}

/* ========================================================= */

void FLEXCAN0_init(void)
{
    PCC->PCCn[PCC_FlexCAN0_INDEX] |= PCC_PCCn_CGC_MASK;

    CAN0->MCR |= CAN_MCR_MDIS_MASK;

    CAN0->CTRL1 &= ~CAN_CTRL1_CLKSRC_MASK;

    CAN0->MCR &= ~CAN_MCR_MDIS_MASK;

    while (!((CAN0->MCR & CAN_MCR_FRZACK_MASK) >> CAN_MCR_FRZACK_SHIFT))
    {
    }

    CAN0->CTRL1 = 0x00DB0006U;

    for (int i = 0; i < 128; i++)
    {
        CAN0->RAMn[i] = 0U;
    }

    for (int i = 0; i < 16; i++)
    {
        CAN0->RXIMR[i] = 0xFFFFFFFFU;
    }

    CAN0->RXMGMASK = 0x1FFFFFFFU;

    CAN0->RAMn[CAN_RX_MB * 4U + 0U] = 0x04000000U;
    CAN0->RAMn[CAN_RX_MB * 4U + 1U] = CAN_ID_REG;

    CAN0->IFLAG1 = (1UL << CAN_RX_MB);

    CAN0->MCR = 0x0000001FU;

    while ((CAN0->MCR & CAN_MCR_FRZACK_MASK) >> CAN_MCR_FRZACK_SHIFT)
    {
    }

    while ((CAN0->MCR & CAN_MCR_NOTRDY_MASK) >> CAN_MCR_NOTRDY_SHIFT)
    {
    }
}

/* ========================================================= */

int main(void)
{
    ftm_state_t ftmStateStruct;

    uint32_t word2 = 0U;
    uint32_t word3 = 0U;

    uint8_t command = 0U;
    uint8_t gas_status = 0U;
    uint8_t fire_hold_status = 0U;
    uint8_t motion_status = 0U;

    uint8_t dist1_high = 0U;
    uint8_t dist1_low = 0U;
    uint8_t dist2_high = 0U;
    uint8_t dist2_low = 0U;

    uint16_t dist1_cm = 999U;
    uint16_t dist2_cm = 999U;

    uint8_t raw_input_cmd = 0U;

    uint8_t sensor_entry_now = 0U;
    uint8_t sensor_exit_now = 0U;
    uint8_t button_entry_now = 0U;
    uint8_t button_exit_now = 0U;
    uint8_t member_button_now = 0U;

    uint16_t no_can_time = 0U;
    uint8_t can_ok = 0U;

    WDOG->CNT = 0xD928C520U;
    WDOG->TOVAL = 0x0000FFFFU;
    WDOG->CS = 0x00002100U;

    CLOCK_SYS_Init(g_clockManConfigsArr,
                   CLOCK_MANAGER_CONFIG_CNT,
                   g_clockManCallbacksArr,
                   CLOCK_MANAGER_CALLBACK_CNT);

    CLOCK_SYS_UpdateConfiguration(0U,
                                  CLOCK_MANAGER_POLICY_AGREEMENT);

    PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0,
                  g_pin_mux_InitConfigArr0);

    PORT_init();

    SPI_MasterInit(&spi_pal_1_Instance,
                   &LPSPI_0_MasterInitConfig0);

    LCD_Init();
    LCD_Clear();
    LCD_PrintLine(0U, "SMART PARKING   ");
    LCD_PrintLine(1U, "4 spots left    ");
    LCD_PrintLine(2U, "Status: Normal  ");
    LCD_PrintLine(3U, "No motion detect");

    FTM_DRV_Init(SERVO_FTM_INSTANCE,
                 &flexTimer_pwm_1_InitConfig,
                 &ftmStateStruct);

    FTM_DRV_InitPwm(SERVO_FTM_INSTANCE,
                    &flexTimer_pwm_1_PwmConfig);

    Servo1_Set0Deg();
    Servo2_Set0Deg();

    FLEXCAN0_init();

    for (;;)
    {
        if ((CAN0->IFLAG1 & (1UL << CAN_RX_MB)) != 0U)
        {
            word2 = CAN0->RAMn[CAN_RX_MB * 4U + 2U];
            word3 = CAN0->RAMn[CAN_RX_MB * 4U + 3U];

            command = (uint8_t)((word2 >> 24) & 0xFFU);
            gas_status = (uint8_t)((word2 >> 16) & 0xFFU);
            motion_status = (uint8_t)((word2 >> 8) & 0xFFU);
            dist1_high = (uint8_t)(word2 & 0xFFU);

            dist1_low = (uint8_t)((word3 >> 24) & 0xFFU);
            dist2_high = (uint8_t)((word3 >> 16) & 0xFFU);
            dist2_low = (uint8_t)((word3 >> 8) & 0xFFU);

            raw_input_cmd = (uint8_t)(word3 & 0xFFU);

            if (command == 0xA5U)
            {
                gas_status = (gas_status != 0U) ? 1U : 0U;
                motion_status = (motion_status != 0U) ? 1U : 0U;

                dist1_cm = ((uint16_t)dist1_high << 8U) | dist1_low;
                dist2_cm = ((uint16_t)dist2_high << 8U) | dist2_low;

                sensor_entry_now = ((raw_input_cmd & CMD_SENSOR_ENTRY) != 0U) ? 1U : 0U;
                sensor_exit_now  = ((raw_input_cmd & CMD_SENSOR_EXIT)  != 0U) ? 1U : 0U;

                button_entry_now = ((raw_input_cmd & CMD_BUTTON_ENTRY) != 0U) ? 1U : 0U;
                button_exit_now  = ((raw_input_cmd & CMD_BUTTON_EXIT)  != 0U) ? 1U : 0U;

                member_button_now = ((raw_input_cmd & CMD_LCD_MEMBER) != 0U) ? 1U : 0U;

                if (Distance_IsDetected(dist1_cm) == 1U)
                {
                    sensor_entry_now = 1U;
                }

                if (Distance_IsDetected(dist2_cm) == 1U)
                {
                    sensor_exit_now = 1U;
                }

                no_can_time = 0U;
                can_ok = 1U;
            }
            else
            {
                sensor_entry_now = 0U;
                sensor_exit_now = 0U;
                button_entry_now = 0U;
                button_exit_now = 0U;
                member_button_now = 0U;
                can_ok = 0U;
            }

            (void)CAN0->TIMER;

            CAN0->IFLAG1 = (1UL << CAN_RX_MB);
        }
        else
        {
            if (no_can_time < 5000U)
            {
                no_can_time += MAIN_LOOP_DELAY_MS;
            }

            if (no_can_time >= CAN_LOST_TIMEOUT_MS)
            {
                gas_status = 0U;
                motion_status = 0U;

                sensor_entry_now = 0U;
                sensor_exit_now = 0U;
                button_entry_now = 0U;
                button_exit_now = 0U;
                member_button_now = 0U;

                can_ok = 0U;
            }
        }

        /*
         * Khi có gas: báo cháy ngay.
         * Khi hết gas: giữ báo cháy thêm 5 giây.
         */
        fire_hold_status = Fire_Hold_Task(gas_status);

        if (can_ok == 1U)
        {
            Parking_Control_Task(fire_hold_status,
                                 sensor_entry_now,
                                 sensor_exit_now,
                                 button_entry_now,
                                 button_exit_now);
        }

        Buzzer_Alarm_Task(fire_hold_status);

        LED_Task(fire_hold_status,
                 motion_status);

        Servo_Task(fire_hold_status);

        LCD_Task(fire_hold_status,
                 motion_status,
                 member_button_now);

        OSIF_TimeDelay(MAIN_LOOP_DELAY_MS);

        if (exit_code != 0)
        {
            break;
        }
    }

    return exit_code;
}

/* END main */
