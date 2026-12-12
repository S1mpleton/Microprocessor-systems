#define MODE_FAST_PWM 1
#define MODE_PHASE_PWM 2
#define MODE_NORMAL   3
#define MODE_CTC      4

#ifndef LAB8_MODE
#define LAB8_MODE MODE_CTC // Select MODE_FAST_PWM, MODE_PHASE_PWM, MODE_NORMAL, or MODE_CTC.
#endif

#ifndef F_CPU
#define F_CPU 1000000UL
#endif

#include <avr/interrupt.h>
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
#define NORMAL_PIN _BV(PB2)
#define CTC_COMPAT_PIN _BV(PD7)
#define BUTTON_PLUS _BV(PD2)
#define BUTTON_MINUS _BV(PD3)
#define BUTTON_MASK (BUTTON_PLUS | BUTTON_MINUS)
#define DEBOUNCE_TICKS ((F_CPU / 64UL * 15UL + 999UL) / 1000UL)

#if LAB8_MODE == MODE_FAST_PWM || LAB8_MODE == MODE_PHASE_PWM

static void set_value(uint8_t value)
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

#elif LAB8_MODE == MODE_NORMAL

static volatile uint8_t duty = INITIAL_VALUE;

#if NORMAL_DIVIDER <= 8

// With a short timer tick the compare ISR can arrive too late. In that case,
// Timer0 overflow starts each period and one ISR generates its shorter phase.
// Each loop takes four CPU cycles, with the final branch taking one less.
// The cycles of OUT and the extra NOPs give the exact pulse length.
#define WRITE_PULSE(nops, delay_loop) \
    __asm__ __volatile__( \
        "out %[port], %[active]\n\t" nops delay_loop \
        "out %[port], %[idle]" \
        : [loops] "+&w" (loops) \
        : [port] "I" (_SFR_IO_ADDR(PORTB)), [active] "r" (active), [idle] "r" (idle) \
        : "cc", "memory")

#define LOOP_DELAY "1: sbiw %[loops], 1\n\tbrne 1b\n\t"
#define NOP "nop\n\t"

static inline __attribute__((always_inline)) void write_pulse(uint8_t active, uint8_t idle, uint16_t cycles)
{
    uint16_t loops = cycles / 4;

    switch (cycles) {
    case 1: WRITE_PULSE("", ""); return;
    case 2: WRITE_PULSE(NOP, ""); return;
    case 3: WRITE_PULSE(NOP NOP, ""); return;
    }

    switch (cycles % 4) {
    case 0: WRITE_PULSE("", LOOP_DELAY); break;
    case 1: WRITE_PULSE(NOP, LOOP_DELAY); break;
    case 2: WRITE_PULSE(NOP NOP, LOOP_DELAY); break;
    case 3: WRITE_PULSE(NOP NOP NOP, LOOP_DELAY); break;
    }
}

ISR(TIMER0_OVF_vect)
{
    uint8_t value = duty;
    uint8_t low = PORTB & ~NORMAL_PIN;

    if (value == 0) {
        PORTB = low;
    } else if (value == UINT8_MAX) {
        PORTB = low | NORMAL_PIN;
    } else if (value <= 128) {
        write_pulse(low | NORMAL_PIN, low, (uint16_t)value * NORMAL_DIVIDER);
    } else {
        write_pulse(low, low | NORMAL_PIN, (256u - value) * NORMAL_DIVIDER);
    }
}

#else

ISR(TIMER0_OVF_vect)
{
    uint8_t value = duty;
    OCR0 = value;
    if (value != 0) {
        PORTB |= NORMAL_PIN;
    } else {
        PORTB &= ~NORMAL_PIN;
    }
}

ISR(TIMER0_COMP_vect)
{
    if (OCR0 != UINT8_MAX) {
        PORTB &= ~NORMAL_PIN;
    }
}

#endif

static void set_value(uint8_t value)
{
    duty = value;
}

#elif LAB8_MODE == MODE_CTC

static volatile uint8_t compare_value = INITIAL_VALUE;

ISR(TIMER0_COMP_vect)
{
    PORTD ^= CTC_COMPAT_PIN; // Mirror CTC on the original PD7 connection.
    // OCR0 is unbuffered in CTC. A shorter period must not miss its match.
    uint8_t next = compare_value;
    if (OCR0 != next) {
        OCR0 = next;
        if (TCNT0 > next) {
            TCNT0 = 0;
        }
    }
}

static void set_value(uint8_t value)
{
    compare_value = value;
}

#else
#error "LAB8_MODE must be MODE_FAST_PWM, MODE_PHASE_PWM, MODE_NORMAL, or MODE_CTC"
#endif

static inline uint8_t read_buttons(void)
{
    return (uint8_t)~PIND & BUTTON_MASK;
}

static void adjust_with_buttons(void)
{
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

static void init_timer0(void)
{
    OCR0 = INITIAL_VALUE;

#if LAB8_MODE == MODE_FAST_PWM
    DDRB |= OC0_PIN;
    TCCR0 = _BV(WGM01) | _BV(WGM00) | _BV(COM01) | TIMER0_CLOCK(FAST_DIVIDER);
#elif LAB8_MODE == MODE_PHASE_PWM
    DDRB |= OC0_PIN;
    TCCR0 = _BV(WGM00) | _BV(COM01) | TIMER0_CLOCK(PHASE_DIVIDER);
#elif LAB8_MODE == MODE_NORMAL
    DDRB |= NORMAL_PIN;
    TIMSK |= _BV(TOIE0);
#if NORMAL_DIVIDER > 8
    TIMSK |= _BV(OCIE0);
#endif
    TCCR0 = TIMER0_CLOCK(NORMAL_DIVIDER);
#elif LAB8_MODE == MODE_CTC
    DDRB |= OC0_PIN;
    DDRD |= CTC_COMPAT_PIN;
    TIMSK |= _BV(OCIE0);
    TCCR0 = _BV(WGM01) | _BV(COM00) | TIMER0_CLOCK(256);
#endif
}

int main(void)
{
    DDRD &= ~BUTTON_MASK;
    PORTD |= BUTTON_MASK;
    // Measure contact settling in real time, including time spent in PWM ISRs.
    TCCR1B = _BV(CS11) | _BV(CS10);
    init_timer0();

#if LAB8_MODE == MODE_NORMAL || LAB8_MODE == MODE_CTC
    sei();
#endif
    adjust_with_buttons();
}
