#ifndef F_CPU
#define F_CPU 1000000UL
#endif

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdbool.h>
#include <util/atomic.h>

#include "../common/lcd.h"
#include "../common/snake_buttons.h"
#include "../common/snake.h"

#define TIMER1_PRESCALER 256UL

static volatile bool step_due;

ISR(TIMER1_COMPA_vect)
{
    step_due = true;
}

static void start_step_timer(uint16_t interval_ms)
{
    uint16_t top = F_CPU / 1000UL * interval_ms / TIMER1_PRESCALER - 1;

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        TCCR1B = 0;
        TCNT1 = 0;
        OCR1A = top;
        TIFR = _BV(OCF1A);
        step_due = false;
        TCCR1B = _BV(WGM12) | _BV(CS12);
    }
}

int main(void)
{
    Snake game;
    char screen[FIELD_CELLS];
    uint16_t interval_ms = START_INTERVAL_MS;
    Direction requested = DIR_NONE;

    buttons_init();
    lcd_init();
    snake_reset(&game);
    snake_draw(&game, screen);
    lcd_write_screen(screen);

    TIMSK |= _BV(OCIE1A);
    start_step_timer(interval_ms);
    sei();

    for (;;) {
        Direction pressed = buttons_direction();
        if (pressed != DIR_NONE) {
            requested = pressed;
        }
        if (!step_due) {
            continue;
        }
        step_due = false;

        SnakeStep step = snake_step(&game, requested);
        requested = DIR_NONE;
        if (step == SNAKE_COLLISION) {
            TCCR1B = 0;
            snake_draw_game_over(screen);
            lcd_write_screen(screen);
            _delay_ms(MESSAGE_TIME_MS);
            snake_reset(&game);
            interval_ms = START_INTERVAL_MS;
            start_step_timer(interval_ms);
        } else if (step == SNAKE_ACCELERATE) {
            interval_ms = snake_faster_interval(interval_ms);
            start_step_timer(interval_ms);
        }
        snake_draw(&game, screen);
        lcd_write_screen(screen);
    }
}
