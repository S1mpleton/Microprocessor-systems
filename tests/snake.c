#include <assert.h>
#include <stdio.h>
#include "../common/snake.h"

static void check_mouse(const Snake *game)
{
    assert(game->mouse < FIELD_CELLS);
    for (uint8_t part = 0; part < game->length; ++part) {
        assert(game->mouse != game->body[part]);
    }
}

int main(void)
{
    Snake game;
    snake_reset(&game);
    assert(game.length == 2);
    check_mouse(&game);

    game.body[0] = 15;
    game.body[1] = 14;
    game.mouse = 7;

    assert(snake_step(&game, DIR_LEFT) == SNAKE_MOVED);
    assert(game.body[0] == 0 && game.body[1] == 15);
    assert(game.direction == DIR_RIGHT);
    assert(snake_step(&game, DIR_UP) == SNAKE_MOVED);
    assert(game.body[0] == 16 && game.body[1] == 0);

    game.mouse = 17;
    assert(snake_step(&game, DIR_RIGHT) == SNAKE_MOVED);
    assert(game.length == 3);
    assert(game.body[0] == 17 && game.body[1] == 16 && game.body[2] == 0);
    check_mouse(&game);

    game = (Snake){.body = {17, 16, 0, 1}, .length = 4, .mouse = 8,
                   .direction = DIR_RIGHT};
    assert(snake_step(&game, DIR_UP) == SNAKE_MOVED);
    assert(game.body[0] == 1); // The old tail cell is free after this move.
    assert(snake_step(&game, DIR_UP) == SNAKE_COLLISION);

    game.direction = DIR_RIGHT;
    game.length = 14;
    for (uint8_t part = 0; part < game.length; ++part) {
        game.body[part] = 13 - part;
    }
    game.mouse = 14;
    assert(snake_step(&game, DIR_NONE) == SNAKE_ACCELERATE);
    assert(game.length == 15 && game.body[14] == 0);
    check_mouse(&game);
    game.mouse = 15;
    assert(snake_step(&game, DIR_NONE) == SNAKE_ACCELERATE);
    assert(game.length == 15 && game.body[14] == 1);
    check_mouse(&game);
    assert(snake_faster_interval(START_INTERVAL_MS) < START_INTERVAL_MS);
    assert(snake_faster_interval(120) == 100);
    assert(snake_faster_interval(100) == 100);

    puts("PASS snake rules");
}
