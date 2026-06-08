/*
 * lcd_12864_library.h
 *
 * LCD 12864 ST7920 SPI Library
 */

#ifndef LCD_12864_LIBRARY_H_
#define LCD_12864_LIBRARY_H_

#include <stdint.h>
#include <stdbool.h>

/* Khoi tao LCD 12864 */
void LCD_Init(void);

/* Xoa man hinh LCD */
void LCD_Clear(void);

/* Dat con tro LCD */
void LCD_SetCursor(uint8_t row, uint8_t col);

/* In chuoi ky tu ra LCD */
void LCD_Print(const char *str);

#endif /* LCD_12864_LIBRARY_H_ */
