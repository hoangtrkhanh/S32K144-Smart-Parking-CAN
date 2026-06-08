/*
 * lcd_12864_library.c
 *
 * LCD 12864 ST7920 SPI Library
 * CS dieu khien bang GPIO PTB17
 */

#include "lcd_12864_library.h"
#include "sdk_project_config.h"
#include "spi_pal.h"

#include <stdint.h>
#include <stdbool.h>

/*
 * Instance SPI duoc tao tu SPI_PAL Component.
 */
extern spi_instance_t spi_pal_1_Instance;

/*
 * Chan CS LCD.
 * Theo cach test nay:
 * LCD RS / CS -> PTB17
 */
#define LCD_CS_PORT        PTB
#define LCD_CS_PIN         17U

#define LCD_CS_HIGH()      (LCD_CS_PORT->PSOR = (1UL << LCD_CS_PIN))
#define LCD_CS_LOW()       (LCD_CS_PORT->PCOR = (1UL << LCD_CS_PIN))

/*
 * Delay micro giay don gian.
 */
static void delay_us(volatile uint32_t us)
{
    volatile uint32_t cycles = us * 12U;

    while (cycles--)
    {
        __asm("nop");
    }
}

/*
 * Delay mili giay don gian.
 */
static void delay_ms(volatile uint32_t ms)
{
    while (ms--)
    {
        delay_us(1000U);
    }
}

/*
 * Cau hinh PTB17 thanh GPIO Output de lam CS cho LCD.
 */
static void LCD_CS_Init(void)
{
    /*
     * Bat clock cho PORTB.
     */
    PCC->PCCn[PCC_PORTB_INDEX] |= PCC_PCCn_CGC_MASK;

    /*
     * Cau hinh PTB17 la GPIO.
     * MUX(1) = GPIO.
     */
    PORTB->PCR[LCD_CS_PIN] = PORT_PCR_MUX(1);

    /*
     * Cau hinh PTB17 la output.
     */
    PTB->PDDR |= (1UL << LCD_CS_PIN);

    /*
     * Mac dinh keo CS xuong thap.
     */
    LCD_CS_LOW();
}

/*
 * Ghi 1 byte len LCD 12864 ST7920 o che do SPI.
 *
 * isData = false: gui lenh
 * isData = true : gui du lieu ky tu
 */
static void LCD_Write(bool isData, uint8_t byte)
{
    uint8_t tx_buffer[3];

    /*
     * ST7920 serial format:
     * Command sync byte = 0xF8
     * Data sync byte    = 0xFA
     */
    tx_buffer[0] = isData ? 0xFAU : 0xF8U;

    /*
     * Tach 1 byte thanh 2 nibble cao/thap.
     */
    tx_buffer[1] = byte & 0xF0U;
    tx_buffer[2] = (uint8_t)((byte << 4U) & 0xF0U);

    /*
     * Keo CS len cao de chon LCD.
     */
    LCD_CS_HIGH();
    delay_us(5U);

    /*
     * Gui 3 byte qua SPI.
     */
    SPI_MasterTransferBlocking(&spi_pal_1_Instance,
                               tx_buffer,
                               NULL,
                               3U,
                               100U);

    /*
     * Ket thuc truyen, keo CS xuong thap.
     */
    delay_us(5U);
    LCD_CS_LOW();

    /*
     * Cho LCD xu ly lenh/du lieu.
     */
    delay_us(80U);
}

/*
 * Gui lenh cho LCD.
 */
static void LCD_SendCmd(uint8_t cmd)
{
    LCD_Write(false, cmd);
}

/*
 * Gui du lieu ky tu cho LCD.
 */
static void LCD_SendData(uint8_t data)
{
    LCD_Write(true, data);
}

/*
 * Khoi tao LCD 12864 ST7920.
 */
void LCD_Init(void)
{
    /*
     * Khoi tao chan CS PTB17 truoc.
     */
    LCD_CS_Init();

    /*
     * Cho LCD on dinh nguon.
     */
    delay_ms(500U);

    /*
     * Basic instruction set.
     */
    LCD_SendCmd(0x30U);
    delay_ms(5U);

    LCD_SendCmd(0x30U);
    delay_ms(5U);

    /*
     * Display ON, Cursor OFF, Blink OFF.
     */
    LCD_SendCmd(0x0CU);
    delay_ms(5U);

    /*
     * Clear display.
     */
    LCD_SendCmd(0x01U);
    delay_ms(20U);

    /*
     * Entry mode set.
     */
    LCD_SendCmd(0x06U);
    delay_ms(5U);
}

/*
 * Xoa man hinh LCD.
 */
void LCD_Clear(void)
{
    LCD_SendCmd(0x01U);
    delay_ms(20U);
}

/*
 * Dat vi tri con tro.
 *
 * LCD 12864 ST7920 text mode:
 * Dong 0: 0x80
 * Dong 1: 0x90
 * Dong 2: 0x88
 * Dong 3: 0x98
 */
void LCD_SetCursor(uint8_t row, uint8_t col)
{
    uint8_t addr;

    switch (row)
    {
        case 0:
            addr = 0x80U;
            break;

        case 1:
            addr = 0x90U;
            break;

        case 2:
            addr = 0x88U;
            break;

        case 3:
            addr = 0x98U;
            break;

        default:
            addr = 0x80U;
            break;
    }

    LCD_SendCmd((uint8_t)(addr + col));
}

/*
 * In chuoi ky tu ra LCD.
 */
void LCD_Print(const char *str)
{
    while (*str != '\0')
    {
        LCD_SendData((uint8_t)(*str));
        str++;
    }
}
