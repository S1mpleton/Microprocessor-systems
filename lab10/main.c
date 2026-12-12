#ifndef F_CPU
#define F_CPU 8000000UL
#endif

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <util/atomic.h>
#include <util/twi.h>

#include "../common/lcd.h"

#ifndef LAB10_VARIANT
#define LAB10_VARIANT 2
#endif
#ifndef LAB10_GROUP
#define LAB10_GROUP 8
#endif

#if LAB10_VARIANT == 1 || LAB10_VARIANT == 2
#define SENSOR_BITS 9
#define FRACTION_FORMAT "%u"
#define FRACTION_SCALE 10
#elif LAB10_VARIANT == 3 || LAB10_VARIANT == 4
#define SENSOR_BITS 10
#define FRACTION_FORMAT "%02u"
#define FRACTION_SCALE 100
#elif LAB10_VARIANT == 5
#define SENSOR_BITS 11
#define FRACTION_FORMAT "%03u"
#define FRACTION_SCALE 1000
#else
#error "LAB10_VARIANT must be between 1 and 5"
#endif

#define SENSOR_INTERRUPT (LAB10_VARIANT == 2 || LAB10_VARIANT == 4)
#define SENSOR_CONFIG (((SENSOR_BITS - 9) << 5) | (SENSOR_INTERRUPT << 1))
#define SENSOR_ADDRESS (0x90 | ((LAB10_GROUP & 7) << 1))

#define REG_TEMP 0x00
#define REG_CONFIG 0x01
#define REG_HYST 0x02
#define REG_LIMIT 0x03

#define TEMP_LOW 30
#define TEMP_HIGH 32
#define STEPS_PER_DEGREE 16
#define ALERT_PIN _BV(PD2)
#define TWI_TIMEOUT_CHECKS 200

static void twi_init(void)
{
    TWSR = 0;
    // 100 kHz at 8 MHz. Retain TWBR >= 10 at lower CPU clocks.
    TWBR = F_CPU >= 3600000UL ? (F_CPU / 100000UL - 16) / 2 : 10;
    TWCR = _BV(TWEN);
}

static bool twi_wait(uint8_t expected)
{
    for (uint8_t attempt = 0; attempt < TWI_TIMEOUT_CHECKS; ++attempt) {
        if (TWCR & _BV(TWINT)) {
            return TW_STATUS == expected;
        }
        _delay_us(10);
    }
    return false;
}

static bool twi_start(uint8_t expected)
{
    TWCR = _BV(TWINT) | _BV(TWSTA) | _BV(TWEN);
    return twi_wait(expected);
}

static bool twi_stop(void)
{
    TWCR = _BV(TWINT) | _BV(TWSTO) | _BV(TWEN);
    for (uint8_t attempt = 0; attempt < TWI_TIMEOUT_CHECKS; ++attempt) {
        if (!(TWCR & _BV(TWSTO))) {
            return true;
        }
        _delay_us(10);
    }
    TWCR = 0;
    twi_init();
    return false;
}

static bool twi_write(uint8_t data, uint8_t expected)
{
    TWDR = data;
    TWCR = _BV(TWINT) | _BV(TWEN);
    return twi_wait(expected);
}

static bool twi_read(uint8_t *data, bool ack)
{
    TWCR = _BV(TWINT) | _BV(TWEN) | (ack ? _BV(TWEA) : 0);
    if (!twi_wait(ack ? TW_MR_DATA_ACK : TW_MR_DATA_NACK)) {
        return false;
    }
    *data = TWDR;
    return true;
}

static bool sensor_select(uint8_t reg)
{
    return twi_start(TW_START)
        && twi_write(SENSOR_ADDRESS | TW_WRITE, TW_MT_SLA_ACK)
        && twi_write(reg, TW_MT_DATA_ACK);
}

static bool sensor_write(uint8_t reg, const uint8_t *data, uint8_t count)
{
    bool ok = sensor_select(reg);
    for (uint8_t i = 0; i < count && ok; ++i) {
        ok = twi_write(data[i], TW_MT_DATA_ACK);
    }
    return twi_stop() && ok;
}

static bool sensor_init(void)
{
    const uint8_t lower[] = {TEMP_LOW, 0};
    const uint8_t upper[] = {TEMP_HIGH, 0};
    const uint8_t config = SENSOR_CONFIG;
    return sensor_write(REG_HYST, lower, sizeof lower)
        && sensor_write(REG_LIMIT, upper, sizeof upper)
        && sensor_write(REG_CONFIG, &config, sizeof config);
}

static bool sensor_read_temperature(int16_t *value)
{
    uint8_t high = 0, low = 0;
    bool ok = sensor_select(REG_TEMP)
        && twi_start(TW_REP_START)
        && twi_write(SENSOR_ADDRESS | TW_READ, TW_MR_SLA_ACK)
        && twi_read(&high, true)
        && twi_read(&low, false);
    if (!twi_stop() || !ok) {
        return false;
    }

    // The high byte is signed. The low nibble of the full word is unused.
    int16_t whole = high & 0x80 ? (int16_t)high - 256 : high;
    *value = whole * STEPS_PER_DEGREE + (low >> 4);
    return true;
}

#if SENSOR_INTERRUPT
static volatile bool alert_pending;

ISR(INT0_vect)
{
    alert_pending = true;
}

static bool take_alert(void)
{
    bool alert;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        alert = alert_pending;
        alert_pending = false;
    }
    return alert;
}

static bool interrupt_cooling(bool cooling, int16_t temperature, bool first_sample)
{
    // Reading the sensor clears its ALERT output in interrupt mode.
    bool alert = take_alert();
    if (first_sample || alert) {
        if (temperature >= TEMP_HIGH * STEPS_PER_DEGREE) {
            return true;
        }
        if (temperature < TEMP_LOW * STEPS_PER_DEGREE) {
            return false;
        }
        // The sensor alternates high and low alerts across the hysteresis band.
        if (alert) {
            return !cooling;
        }
    }
    return cooling;
}
#endif

static void display_temperature(int16_t temperature, bool cooling)
{
    char line[LCD_COLUMNS + 1];
    unsigned magnitude = temperature < 0 ? -temperature : temperature;
    unsigned fraction = magnitude % STEPS_PER_DEGREE * FRACTION_SCALE / STEPS_PER_DEGREE;

    snprintf(line, sizeof line, "T:%s%u." FRACTION_FORMAT "C %s",
             temperature < 0 ? "-" : "", magnitude / STEPS_PER_DEGREE,
             fraction, cooling ? "ON" : "OFF");
    lcd_write_line(0, line);
}

int main(void)
{
    DDRD &= ~ALERT_PIN;
    PORTD |= ALERT_PIN;
    PORTB = 0xff; // STK500 LEDs are active-low.
    DDRB = 0xff;

    lcd_init();
    char limits[LCD_COLUMNS + 1];
    snprintf(limits, sizeof limits, "L:%d C H:%d C", TEMP_LOW, TEMP_HIGH);
    lcd_write_line(1, limits);
    twi_init();

#if SENSOR_INTERRUPT
    MCUCR = (MCUCR & ~(_BV(ISC01) | _BV(ISC00))) | _BV(ISC01);
    GIFR = _BV(INTF0);
    GICR |= _BV(INT0);
    sei();
#endif

    bool configured = false;
    bool cooling = false;
    for (;;) {
#if SENSOR_INTERRUPT
        bool first_sample = !configured;
#endif
        if (!configured) {
            configured = sensor_init();
        }

        int16_t temperature;
        if (configured && sensor_read_temperature(&temperature)) {
#if SENSOR_INTERRUPT
            cooling = interrupt_cooling(cooling, temperature, first_sample);
#else
            cooling = !(PIND & ALERT_PIN);
#endif
            display_temperature(temperature, cooling);
        } else {
            configured = false;
            cooling = false;
#if SENSOR_INTERRUPT
            take_alert();
#endif
            lcd_write_line(0, "TCN75A I2C error");
        }
        PORTB = cooling ? 0x00 : 0xff;
        _delay_ms(100);
    }
}
