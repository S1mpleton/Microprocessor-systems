#include <avr/interrupt.h>
#include "timer0.h"

#define OUTPUT_PIN _BV(PB2)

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
    uint8_t low = PORTB & ~OUTPUT_PIN;

    if (value == 0) {
        PORTB = low;
    } else if (value == UINT8_MAX) {
        PORTB = low | OUTPUT_PIN;
    } else if (value <= 128) {
        write_pulse(low | OUTPUT_PIN, low, (uint16_t)value * NORMAL_DIVIDER);
    } else {
        write_pulse(low, low | OUTPUT_PIN, (256u - value) * NORMAL_DIVIDER);
    }
}

#else

ISR(TIMER0_OVF_vect)
{
    uint8_t value = duty;
    OCR0 = value;
    if (value != 0) {
        PORTB |= OUTPUT_PIN;
    } else {
        PORTB &= ~OUTPUT_PIN;
    }
}

ISR(TIMER0_COMP_vect)
{
    if (OCR0 != UINT8_MAX) {
        PORTB &= ~OUTPUT_PIN;
    }
}

#endif

static void set_duty(uint8_t value)
{
    duty = value;
}

int main(void)
{
    DDRB |= OUTPUT_PIN;
    OCR0 = INITIAL_VALUE;
    TIMSK |= _BV(TOIE0);
#if NORMAL_DIVIDER > 8
    TIMSK |= _BV(OCIE0);
#endif
    TCCR0 = TIMER0_CLOCK(NORMAL_DIVIDER);
    sei();
    adjust_with_buttons(set_duty);
}
