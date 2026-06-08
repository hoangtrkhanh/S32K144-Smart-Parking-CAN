#include "sdk_project_config.h"
#include "clock_config.h"

#include <stdint.h>
#include <stdbool.h>

volatile int exit_code = 0;

/* ================= GAS SENSOR CONFIG ================= */

#define GAS_D0_PIN              5U
#define GAS_D0_READ()           ((PTD->PDIR >> GAS_D0_PIN) & 1U)
#define GAS_ACTIVE_LOW          1U

/* ================= PIR SENSOR CONFIG ================= */

#define PIR_PIN                 10U
#define PIR_READ()              ((PTD->PDIR >> PIR_PIN) & 1U)
#define PIR_ACTIVE_HIGH         1U

/* ================= HC-SR04 SENSOR 1 CONFIG ================= */

#define TRIG1_PIN               0U
#define ECHO1_PIN               17U

#define TRIG1_HIGH()            (PTE->PSOR = (1UL << TRIG1_PIN))
#define TRIG1_LOW()             (PTE->PCOR = (1UL << TRIG1_PIN))
#define ECHO1_READ()            ((PTD->PDIR >> ECHO1_PIN) & 1U)

/* ================= HC-SR04 SENSOR 2 CONFIG ================= */

#define TRIG2_PIN               14U
#define ECHO2_PIN               13U

#define TRIG2_HIGH()            (PTD->PSOR = (1UL << TRIG2_PIN))
#define TRIG2_LOW()             (PTD->PCOR = (1UL << TRIG2_PIN))
#define ECHO2_READ()            ((PTD->PDIR >> ECHO2_PIN) & 1U)

/* ================= BUTTON CONFIG ================= */

#define ENTRY_BUTTON_PIN        8U
#define EXIT_BUTTON_PIN         9U

/*
 * Button mới PTD11:
 * Giữ button này để CAN B đổi LCD sang màn hình thành viên.
 */
#define LCD_MEMBER_BUTTON_PIN   11U

#define ENTRY_BUTTON_READ()     ((PTD->PDIR >> ENTRY_BUTTON_PIN) & 1U)
#define EXIT_BUTTON_READ()      ((PTD->PDIR >> EXIT_BUTTON_PIN) & 1U)
#define LCD_MEMBER_BUTTON_READ() ((PTD->PDIR >> LCD_MEMBER_BUTTON_PIN) & 1U)

#define BUTTON_ACTIVE_LOW       1U

/* ================= DISTANCE CONFIG ================= */

#define DIST_THRESHOLD_CM       8U

/* ================= CAN CMD CONFIG ================= */

/*
 * Bit 0: cảm biến cổng vào
 * Bit 1: cảm biến cổng ra
 * Bit 2: button cổng vào
 * Bit 3: button cổng ra
 * Bit 4: button đổi màn hình LCD thành viên
 */
#define CMD_SENSOR_ENTRY        0x01U
#define CMD_SENSOR_EXIT         0x02U
#define CMD_BUTTON_ENTRY        0x04U
#define CMD_BUTTON_EXIT         0x08U
#define CMD_LCD_MEMBER          0x10U

#define CAN_ID_REG              0x15540000U

#define MAIN_LOOP_DELAY_MS      5U
#define SENSOR_GAP_DELAY_MS     5U

/* ========================================================= */

void delay_ms(uint32_t ms)
{
    volatile uint32_t n = ms * 4000U;

    while (n--)
    {
        __asm("nop");
    }
}

void delay_us(uint32_t us)
{
    volatile uint32_t n = us * 4U;

    while (n--)
    {
        __asm("nop");
    }
}

/* ========================================================= */

void PORT_init(void)
{
    PCC->PCCn[PCC_PORTE_INDEX] |= PCC_PCCn_CGC_MASK;

    /*
     * PTE0: TRIG cảm biến 1
     * PTE4, PTE5: CAN0 RX/TX
     */
    PORTE->PCR[TRIG1_PIN] = PORT_PCR_MUX(1U);
    PORTE->PCR[4] = PORT_PCR_MUX(5U);
    PORTE->PCR[5] = PORT_PCR_MUX(5U);

    PTE->PDDR |= (1UL << TRIG1_PIN);
    TRIG1_LOW();

    PCC->PCCn[PCC_PORTD_INDEX] |= PCC_PCCn_CGC_MASK;

    /*
     * Gas D0 input
     */
    PORTD->PCR[GAS_D0_PIN] = PORT_PCR_MUX(1U) |
                              PORT_PCR_PE_MASK |
                              PORT_PCR_PS_MASK;

    PTD->PDDR &= ~(1UL << GAS_D0_PIN);

    /*
     * PIR input
     */
    PORTD->PCR[PIR_PIN] = PORT_PCR_MUX(1U) |
                           PORT_PCR_PE_MASK;

    PTD->PDDR &= ~(1UL << PIR_PIN);

    /*
     * ECHO cảm biến 1
     */
    PORTD->PCR[ECHO1_PIN] = PORT_PCR_MUX(1U);
    PTD->PDDR &= ~(1UL << ECHO1_PIN);

    /*
     * TRIG cảm biến 2
     */
    PORTD->PCR[TRIG2_PIN] = PORT_PCR_MUX(1U);
    PTD->PDDR |= (1UL << TRIG2_PIN);
    TRIG2_LOW();

    /*
     * ECHO cảm biến 2
     */
    PORTD->PCR[ECHO2_PIN] = PORT_PCR_MUX(1U);
    PTD->PDDR &= ~(1UL << ECHO2_PIN);

    /*
     * Button cổng vào PTD8
     */
    PORTD->PCR[ENTRY_BUTTON_PIN] = PORT_PCR_MUX(1U) |
                                    PORT_PCR_PE_MASK |
                                    PORT_PCR_PS_MASK;

    PTD->PDDR &= ~(1UL << ENTRY_BUTTON_PIN);

    /*
     * Button cổng ra PTD9
     */
    PORTD->PCR[EXIT_BUTTON_PIN] = PORT_PCR_MUX(1U) |
                                   PORT_PCR_PE_MASK |
                                   PORT_PCR_PS_MASK;

    PTD->PDDR &= ~(1UL << EXIT_BUTTON_PIN);

    /*
     * Button đổi LCD thành viên PTD11
     */
    PORTD->PCR[LCD_MEMBER_BUTTON_PIN] = PORT_PCR_MUX(1U) |
                                         PORT_PCR_PE_MASK |
                                         PORT_PCR_PS_MASK;

    PTD->PDDR &= ~(1UL << LCD_MEMBER_BUTTON_PIN);
}

/* ========================================================= */

uint8_t GAS_ReadStatus(void)
{
    uint8_t raw;

    raw = (uint8_t)GAS_D0_READ();

#if GAS_ACTIVE_LOW
    return (raw == 0U) ? 1U : 0U;
#else
    return (raw == 1U) ? 1U : 0U;
#endif
}

uint8_t PIR_ReadMotion(void)
{
    uint8_t raw;

    raw = (uint8_t)PIR_READ();

#if PIR_ACTIVE_HIGH
    return (raw == 1U) ? 1U : 0U;
#else
    return (raw == 0U) ? 1U : 0U;
#endif
}

uint8_t Entry_Button_Read(void)
{
    uint8_t raw;

    raw = (uint8_t)ENTRY_BUTTON_READ();

#if BUTTON_ACTIVE_LOW
    return (raw == 0U) ? 1U : 0U;
#else
    return (raw == 1U) ? 1U : 0U;
#endif
}

uint8_t Exit_Button_Read(void)
{
    uint8_t raw;

    raw = (uint8_t)EXIT_BUTTON_READ();

#if BUTTON_ACTIVE_LOW
    return (raw == 0U) ? 1U : 0U;
#else
    return (raw == 1U) ? 1U : 0U;
#endif
}

uint8_t LCD_Member_Button_Read(void)
{
    uint8_t raw;

    raw = (uint8_t)LCD_MEMBER_BUTTON_READ();

#if BUTTON_ACTIVE_LOW
    return (raw == 0U) ? 1U : 0U;
#else
    return (raw == 1U) ? 1U : 0U;
#endif
}

/* ========================================================= */

static uint8_t Distance_IsDetected(uint16_t distance_cm)
{
    if ((distance_cm > 0U) && (distance_cm < DIST_THRESHOLD_CM))
    {
        return 1U;
    }

    return 0U;
}

/* ========================================================= */

uint16_t HC_SR04_1_measure(void)
{
    uint32_t count = 0U;
    uint32_t timeout = 0U;

    TRIG1_LOW();
    delay_us(2U);

    TRIG1_HIGH();
    delay_us(10U);
    TRIG1_LOW();

    timeout = 120000U;

    while (!ECHO1_READ())
    {
        if (--timeout == 0U)
        {
            return 999U;
        }
    }

    while (ECHO1_READ())
    {
        count++;
        delay_us(1U);

        if (count > 30000U)
        {
            return 999U;
        }
    }

    return (uint16_t)(count * 17U / 1000U);
}

uint16_t HC_SR04_2_measure(void)
{
    uint32_t count = 0U;
    uint32_t timeout = 0U;

    TRIG2_LOW();
    delay_us(2U);

    TRIG2_HIGH();
    delay_us(10U);
    TRIG2_LOW();

    timeout = 120000U;

    while (!ECHO2_READ())
    {
        if (--timeout == 0U)
        {
            return 999U;
        }
    }

    while (ECHO2_READ())
    {
        count++;
        delay_us(1U);

        if (count > 30000U)
        {
            return 999U;
        }
    }

    return (uint16_t)(count * 17U / 1000U);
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

    CAN0->MCR = 0x0000001FU;

    while ((CAN0->MCR & CAN_MCR_FRZACK_MASK) >> CAN_MCR_FRZACK_SHIFT)
    {
    }

    while ((CAN0->MCR & CAN_MCR_NOTRDY_MASK) >> CAN_MCR_NOTRDY_SHIFT)
    {
    }
}

/* ========================================================= */

void FLEXCAN0_transmit_status(uint8_t gas_status,
                              uint8_t motion_status,
                              uint16_t dist1_cm,
                              uint16_t dist2_cm,
                              uint8_t input_cmd)
{
    CAN0->IFLAG1 = 0x00000001U;

    CAN0->RAMn[0 * 4 + 2] =
        ((uint32_t)0xA5U << 24) |
        ((uint32_t)(gas_status & 0xFFU) << 16) |
        ((uint32_t)(motion_status & 0xFFU) << 8) |
        ((uint32_t)((dist1_cm >> 8U) & 0xFFU));

    CAN0->RAMn[0 * 4 + 3] =
        ((uint32_t)(dist1_cm & 0xFFU) << 24) |
        ((uint32_t)((dist2_cm >> 8U) & 0xFFU) << 16) |
        ((uint32_t)(dist2_cm & 0xFFU) << 8) |
        ((uint32_t)(input_cmd & 0xFFU));

    CAN0->RAMn[0 * 4 + 1] = CAN_ID_REG;

    CAN0->RAMn[0 * 4 + 0] =
        0x0C400000U | (8U << CAN_WMBn_CS_DLC_SHIFT);
}

/* ========================================================= */

int main(void)
{
    uint8_t gas_status = 0U;
    uint8_t motion_status = 0U;

    uint16_t dist1_cm = 999U;
    uint16_t dist2_cm = 999U;

    uint8_t input_cmd = 0U;
    uint8_t entry_button = 0U;
    uint8_t exit_button = 0U;
    uint8_t lcd_member_button = 0U;

    WDOG->CNT = 0xD928C520U;
    WDOG->TOVAL = 0x0000FFFFU;
    WDOG->CS = 0x00002100U;

    CLOCK_DRV_Init(&clockMan1_InitConfig0);

    PORT_init();

    FLEXCAN0_init();

    for (;;)
    {
        gas_status = GAS_ReadStatus();
        motion_status = PIR_ReadMotion();

        entry_button = Entry_Button_Read();
        exit_button = Exit_Button_Read();
        lcd_member_button = LCD_Member_Button_Read();

        dist1_cm = HC_SR04_1_measure();

        delay_ms(SENSOR_GAP_DELAY_MS);

        dist2_cm = HC_SR04_2_measure();

        input_cmd = 0U;

        if (Distance_IsDetected(dist1_cm) == 1U)
        {
            input_cmd |= CMD_SENSOR_ENTRY;
        }

        if (Distance_IsDetected(dist2_cm) == 1U)
        {
            input_cmd |= CMD_SENSOR_EXIT;
        }

        if (entry_button == 1U)
        {
            input_cmd |= CMD_BUTTON_ENTRY;
        }

        if (exit_button == 1U)
        {
            input_cmd |= CMD_BUTTON_EXIT;
        }

        /*
         * Giữ button PTD11 thì gửi lệnh đổi màn hình LCD sang Group Member.
         * Thả ra thì bit này = 0, CAN B tự quay lại màn hình bình thường.
         */
        if (lcd_member_button == 1U)
        {
            input_cmd |= CMD_LCD_MEMBER;
        }

        FLEXCAN0_transmit_status(gas_status,
                                 motion_status,
                                 dist1_cm,
                                 dist2_cm,
                                 input_cmd);

        delay_ms(MAIN_LOOP_DELAY_MS);

        if (exit_code != 0)
        {
            break;
        }
    }

    return exit_code;
}

/* END main */
