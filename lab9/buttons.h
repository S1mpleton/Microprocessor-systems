#ifndef SNAKE_BUTTONS_H
#define SNAKE_BUTTONS_H

#include <avr/io.h>
#include "snake.h"

static inline void buttons_init(void)
{
    const uint8_t buttons = _BV(PD7) | _BV(PD6) | _BV(PD5) | _BV(PD4);
    DDRD &= ~buttons;
    PORTD |= buttons;
}

static inline Direction buttons_direction(void)
{
    uint8_t released = PIND;
    if (!(released & _BV(PD7))) return DIR_UP;
    if (!(released & _BV(PD6))) return DIR_DOWN;
    if (!(released & _BV(PD5))) return DIR_LEFT;
    if (!(released & _BV(PD4))) return DIR_RIGHT;
    return DIR_NONE;
}

#endif
