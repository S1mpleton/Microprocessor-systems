#include <avr/interrupt.h>
#include "timer0.h"

static volatile uint8_t compare_value = INITIAL_VALUE;

ISR(TIMER0_COMP_vect)
{
    // OCR0 is unbuffered in CTC. A shorter period must not miss its match.
    uint8_t next = compare_value;
    if (OCR0 != next) {
        OCR0 = next;
        if (TCNT0 > next) {
            TCNT0 = 0;
        }
    }
}

static void set_period(uint8_t value)
{
    compare_value = value;
}

int main(void)
{
    DDRB |= OC0_PIN;
    OCR0 = INITIAL_VALUE;
    TIMSK |= _BV(OCIE0);
    TCCR0 = _BV(WGM01) | _BV(COM00) | TIMER0_CLOCK(256);
    sei();
    adjust_with_buttons(set_period);
}
