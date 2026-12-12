#ifndef LCD_H
#define LCD_H

#include <avr/io.h>
#include <stdint.h>
#include <util/delay.h>

#define LCD_COLUMNS 16
#define LCD_ROWS 2

#define LCD_DATA_MASK 0x0f
#define LCD_RS _BV(PA4)
#define LCD_E _BV(PA5)
#define LCD_PINS (LCD_DATA_MASK | LCD_RS | LCD_E)

static inline void lcd_write_nibble(uint8_t nibble)
{
    PORTA = (PORTA & ~LCD_DATA_MASK) | (nibble & LCD_DATA_MASK);
    _delay_us(1);
    PORTA |= LCD_E;
    _delay_us(1);
    PORTA &= ~LCD_E;
    _delay_us(1);
}

static inline void lcd_write_byte(uint8_t value, uint8_t register_select)
{
    PORTA = (PORTA & ~LCD_RS) | register_select;
    lcd_write_nibble(value >> 4);
    lcd_write_nibble(value);

    if (register_select == 0 && (value == 0x01 || value == 0x02)) {
        _delay_ms(2);
    } else {
        _delay_us(50);
    }
}

static inline void lcd_init(void)
{
    DDRA |= LCD_PINS;
    PORTA &= ~LCD_PINS;

    _delay_ms(20);
    lcd_write_nibble(0x03);
    _delay_ms(5);
    lcd_write_nibble(0x03);
    _delay_us(150);
    lcd_write_nibble(0x03);
    _delay_us(150);
    lcd_write_nibble(0x02);
    _delay_us(150);

    lcd_write_byte(0x28, 0); // 4-bit interface, 2 lines.
    lcd_write_byte(0x08, 0);
    lcd_write_byte(0x01, 0);
    lcd_write_byte(0x06, 0);
    lcd_write_byte(0x0c, 0);
}

static inline void lcd_set_row(uint8_t row)
{
    lcd_write_byte(row == 0 ? 0x80 : 0xc0, 0);
}

static inline void lcd_putc(char character)
{
    lcd_write_byte((uint8_t)character, LCD_RS);
}

static inline void lcd_write_screen(const char screen[LCD_ROWS * LCD_COLUMNS])
{
    for (uint8_t row = 0; row < LCD_ROWS; ++row) {
        lcd_set_row(row);
        for (uint8_t col = 0; col < LCD_COLUMNS; ++col) {
            lcd_putc(screen[row * LCD_COLUMNS + col]);
        }
    }
}

static inline void lcd_write_line(uint8_t row, const char *text)
{
    lcd_set_row(row);
    for (uint8_t col = 0; col < LCD_COLUMNS; ++col) {
        lcd_putc(*text ? *text++ : ' ');
    }
}

#endif
