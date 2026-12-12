#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define FIELD_WIDTH 16
#define FIELD_HEIGHT 2
#define FIELD_CELLS (FIELD_WIDTH * FIELD_HEIGHT)
#define START_LENGTH 2
#define MAX_LENGTH 15

#define START_INTERVAL_MS 420
#define MIN_INTERVAL_MS 100
#define INTERVAL_STEP_MS 60
#define MESSAGE_TIME_MS 1500

typedef enum {
    DIR_NONE, DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT
} Direction;

typedef struct {
    uint8_t body[MAX_LENGTH];
    uint8_t length;
    uint8_t mouse;
    Direction direction;
} Snake;

typedef enum {
    SNAKE_MOVED, SNAKE_COLLISION, SNAKE_ACCELERATE
} SnakeStep;

static inline void snake_spawn_mouse(Snake *game)
{
    uint8_t free_cells[FIELD_CELLS];
    uint8_t count = 0;

    for (uint8_t cell = 0; cell < FIELD_CELLS; ++cell) {
        uint8_t part = 0;
        while (part < game->length && game->body[part] != cell) {
            ++part;
        }
        if (part == game->length) {
            free_cells[count++] = cell;
        }
    }

    game->mouse = free_cells[rand() % count];
}

static inline void snake_reset(Snake *game)
{
    game->length = START_LENGTH;
    game->body[0] = 2;
    game->body[1] = 1;
    game->direction = DIR_RIGHT;
    snake_spawn_mouse(game);
}

static inline SnakeStep snake_step(Snake *game, Direction requested)
{
    const Direction opposite[] = {DIR_NONE, DIR_DOWN, DIR_UP, DIR_RIGHT, DIR_LEFT};
    if (requested != DIR_NONE && requested != opposite[game->direction]) {
        game->direction = requested;
    }

    uint8_t x = game->body[0] % FIELD_WIDTH;
    uint8_t y = game->body[0] / FIELD_WIDTH;
    switch (game->direction) {
    case DIR_LEFT:  x = (x + FIELD_WIDTH - 1) % FIELD_WIDTH; break;
    case DIR_RIGHT: x = (x + 1) % FIELD_WIDTH; break;
    case DIR_UP:    y = (y + FIELD_HEIGHT - 1) % FIELD_HEIGHT; break;
    case DIR_DOWN:  y = (y + 1) % FIELD_HEIGHT; break;
    case DIR_NONE:  break;
    }

    uint8_t head = y * FIELD_WIDTH + x;
    bool eats = head == game->mouse;
    bool grows = eats && game->length < MAX_LENGTH;
    uint8_t occupied = game->length - (grows ? 0 : 1);
    for (uint8_t part = 0; part < occupied; ++part) {
        if (game->body[part] == head) {
            return SNAKE_COLLISION;
        }
    }

    // On growth the last segment remains at its old position.
    game->length += grows;
    for (uint8_t part = game->length - 1; part > 0; --part) {
        game->body[part] = game->body[part - 1];
    }
    game->body[0] = head;

    if (eats) {
        snake_spawn_mouse(game);
        if (game->length == MAX_LENGTH) {
            return SNAKE_ACCELERATE;
        }
    }
    return SNAKE_MOVED;
}

static inline uint16_t snake_faster_interval(uint16_t interval_ms)
{
    return interval_ms > MIN_INTERVAL_MS + INTERVAL_STEP_MS
        ? interval_ms - INTERVAL_STEP_MS : MIN_INTERVAL_MS;
}

static inline void snake_draw(const Snake *game, char screen[FIELD_CELLS])
{
    const char head_symbols[] = " ^v<>";
    memset(screen, ' ', FIELD_CELLS);
    screen[game->mouse] = '*';
    for (uint8_t part = 1; part < game->length; ++part) {
        screen[game->body[part]] = 'o';
    }
    screen[game->body[0]] = head_symbols[game->direction];
}

static inline void snake_draw_game_over(char screen[FIELD_CELLS])
{
    memset(screen, ' ', FIELD_CELLS);
    memcpy(screen + 3, "GAME OVER!", sizeof("GAME OVER!") - 1);
}

#endif
