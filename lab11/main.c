#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "../common/lcd.h"
#include "../common/snake_buttons.h"
#include "../common/snake.h"

static QueueHandle_t buttons_queue;
static QueueHandle_t display_queue;

static void buttons_task(void *parameter)
{
    (void)parameter;
    buttons_init();

    for (;;) {
        Direction direction = buttons_direction();
        if (direction != DIR_NONE) {
            xQueueOverwrite(buttons_queue, &direction);
        }
        vTaskDelay(pdMS_TO_TICKS(16));
    }
}

static void game_task(void *parameter)
{
    (void)parameter;

    Snake game;
    char screen[FIELD_CELLS];
    uint16_t interval_ms = START_INTERVAL_MS;

    snake_reset(&game);
    snake_draw(&game, screen);
    xQueueSend(display_queue, screen, portMAX_DELAY);
    TickType_t last_step = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&last_step, pdMS_TO_TICKS(interval_ms));
        Direction requested = DIR_NONE;
        xQueueReceive(buttons_queue, &requested, 0);

        SnakeStep step = snake_step(&game, requested);
        if (step == SNAKE_COLLISION) {
            snake_draw_game_over(screen);
            xQueueSend(display_queue, screen, portMAX_DELAY);
            vTaskDelay(pdMS_TO_TICKS(MESSAGE_TIME_MS));
            xQueueReset(buttons_queue);
            snake_reset(&game);
            interval_ms = START_INTERVAL_MS;
            last_step = xTaskGetTickCount();
        } else if (step == SNAKE_ACCELERATE) {
            interval_ms = snake_faster_interval(interval_ms);
        }
        snake_draw(&game, screen);
        xQueueSend(display_queue, screen, portMAX_DELAY);
    }
}

static void lcd_task(void *parameter)
{
    (void)parameter;
    lcd_init();

    char screen[FIELD_CELLS];
    for (;;) {
        if (xQueueReceive(display_queue, screen, portMAX_DELAY) == pdPASS) {
            lcd_write_screen(screen);
        }
    }
}

int main(void)
{
    buttons_queue = xQueueCreate(1, sizeof(Direction));
    display_queue = xQueueCreate(1, FIELD_CELLS);

    if (buttons_queue != NULL && display_queue != NULL
        && xTaskCreate(buttons_task, "Buttons", configMINIMAL_STACK_SIZE,
                       NULL, tskIDLE_PRIORITY + 1, NULL) == pdPASS
        && xTaskCreate(game_task, "Game", configMINIMAL_STACK_SIZE * 3,
                       NULL, tskIDLE_PRIORITY + 2, NULL) == pdPASS
        && xTaskCreate(lcd_task, "LCD", configMINIMAL_STACK_SIZE * 2,
                       NULL, tskIDLE_PRIORITY + 3, NULL) == pdPASS) {
        vTaskStartScheduler();
    }

    lcd_init();
    lcd_write_line(0, "FreeRTOS error");
    for (;;) {
    }
}
