#ifndef LAB8_TIMER0_H
#define LAB8_TIMER0_H

#ifndef F_CPU
#define F_CPU 1000000UL
#endif

#include <avr/io.h>
#include <stdint.h>

#ifndef LAB8_TEAM
#define LAB8_TEAM 2
#endif

// Prescalers from the assignment table, in the order of tasks 1, 2, and 3.
#if LAB8_TEAM == 1
#define FAST_DIVIDER 1
#define PHASE_DIVIDER 8
#define NORMAL_DIVIDER 64
#elif LAB8_TEAM == 2
#define FAST_DIVIDER 8
#define PHASE_DIVIDER 64
#define NORMAL_DIVIDER 256
#elif LAB8_TEAM == 3
#define FAST_DIVIDER 64
#define PHASE_DIVIDER 256
#define NORMAL_DIVIDER 1024
#elif LAB8_TEAM == 4
#define FAST_DIVIDER 256
#define PHASE_DIVIDER 1024
#define NORMAL_DIVIDER 1
#elif LAB8_TEAM == 5
#define FAST_DIVIDER 1024
#define PHASE_DIVIDER 1
#define NORMAL_DIVIDER 8
#else
#error "LAB8_TEAM must be between 1 and 5"
#endif

#define TIMER0_CLOCK(divider) ( \
    (divider) == 1 ? _BV(CS00) : \
    (divider) == 8 ? _BV(CS01) : \
    (divider) == 64 ? _BV(CS01) | _BV(CS00) : \
    (divider) == 256 ? _BV(CS02) : _BV(CS02) | _BV(CS00))

#define INITIAL_VALUE 127
#define OC0_PIN _BV(PB3)
#define BUTTON_PLUS _BV(PD2)
#define BUTTON_MINUS _BV(PD3)
#define BUTTON_MASK (BUTTON_PLUS | BUTTON_MINUS)
#define DEBOUNCE_TICKS ((F_CPU / 64UL * 15UL + 999UL) / 1000UL)

static inline void set_hardware_duty(uint8_t value)
{
    OCR0 = value;

    if (value == 0 || value == UINT8_MAX) {
        // Set the GPIO latch before disconnecting OC0. Fast PWM otherwise
        // produces a narrow pulse at OCR0 = 0.
        if (value == 0) {
            PORTB &= ~OC0_PIN;
        } else {
            PORTB |= OC0_PIN;
        }
        TCCR0 &= ~_BV(COM01);
    } else {
        TCCR0 |= _BV(COM01);
    }
}

static inline uint8_t read_buttons(void)
{
    return (uint8_t)~PIND & BUTTON_MASK;
}

static inline void adjust_with_buttons(void (*set_value)(uint8_t))
{
    DDRD &= ~BUTTON_MASK;
    PORTD |= BUTTON_MASK;
    // Measure contact settling in real time, including time spent in PWM ISRs.
    TCCR1B = _BV(CS11) | _BV(CS10);

    uint8_t value = INITIAL_VALUE;
    uint8_t stable = read_buttons();
    uint8_t candidate = stable;
    uint16_t changed_at = TCNT1;
    for (;;) {
        uint8_t buttons = read_buttons();
        uint16_t now = TCNT1;
        if (buttons != candidate) {
            candidate = buttons;
            changed_at = now;
        }
        if (candidate == stable || (uint16_t)(now - changed_at) < DEBOUNCE_TICKS) {
            continue;
        }

        uint8_t pressed = candidate & ~stable;
        stable = candidate;
        if (pressed == BUTTON_PLUS && value < UINT8_MAX) {
            set_value(++value);
        } else if (pressed == BUTTON_MINUS && value > 0) {
            set_value(--value);
        }
    }
}

#endif
