#include "timer0.h"

int main(void)
{
    DDRB |= OC0_PIN;
    OCR0 = INITIAL_VALUE;
    TCCR0 = _BV(WGM01) | _BV(WGM00) | _BV(COM01) | TIMER0_CLOCK(FAST_DIVIDER);
    adjust_with_buttons(set_hardware_duty);
}
