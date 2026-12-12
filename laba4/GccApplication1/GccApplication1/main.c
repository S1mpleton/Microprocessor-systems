
#include <avr/io.h>
#include <stdint.h>
#include <util/delay.h>
#include <stdlib.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#define LCD_PORT PORTA
#define LCD_RS (1<<4)
#define LCD_E (1<<5)
#define LCD_MASK 0xC0

#define MAX_LEN 12
#define TOTAL_CELLS 32
#define FIELD_WIDTH 16
#define START_LEN 1

typedef enum { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT } Direction;

// Очереди FreeRTOS
QueueHandle_t xQueueButtons; // Очередь для нажатий кнопок
QueueHandle_t xQueueDisplay; // Очередь для передачи экранного буфера

// Переменные игры
Direction current_dir;
volatile uint8_t snake_body[MAX_LEN];
volatile uint8_t snake_len;
volatile uint8_t mouse_pos;

typedef enum _LCDRegistr {
	LCD_IR = 0,
	LCD_DR = 1
} _LCDRegistr;

void LCDWriteBit(_LCDRegistr reg, uint8_t data){
	LCD_PORT &= LCD_MASK;
	if(reg) LCD_PORT |= LCD_RS;
	
	LCD_PORT |= (data >> 4);
	LCD_PORT |= LCD_E;
	_delay_us(40);
	LCD_PORT &= ~LCD_E;
	_delay_us(40);
	
	LCD_PORT &= 0xf0;
	LCD_PORT |= (data & 0x0f);
	LCD_PORT |= LCD_E;
	_delay_us(40);
	LCD_PORT &= ~LCD_E;
	_delay_ms(2);
}

void LCD_Init(){
	DDRA |= ~LCD_MASK;
	_delay_ms(15);
	LCDWriteBit(LCD_IR, 0x33);
	_delay_ms(5);
	LCDWriteBit(LCD_IR, 0x32);
	_delay_ms(5);
	LCDWriteBit(LCD_IR, 0x28);
	_delay_ms(1);
	LCDWriteBit(LCD_IR, 0x06);
	LCDWriteBit(LCD_IR, 0x0C);
	LCDWriteBit(LCD_IR, 0x01);
	_delay_ms(2);
}

void LCD_Clear(){
	LCDWriteBit(LCD_IR, 0x01);
	_delay_ms(2);
}

void LCD_GoToXY(uint8_t row, uint8_t col){
	uint8_t addr = (row == 0) ? 0x00 : 0x40;
	addr += col;
	LCDWriteBit(LCD_IR, 0x80 | addr);
}

void LCD_WriteChar(char c){
	LCDWriteBit(LCD_DR, c);
}

void spawn_mouse(){
	uint8_t free_cells[TOTAL_CELLS];
	uint8_t count = 0;
	
	for(uint8_t i = 0; i < TOTAL_CELLS; i++){
		uint8_t busy = 0;
		for (uint8_t j = 0; j < snake_len; j++) {
			if (snake_body[j] == i) { busy = 1; break; }
		}
		if(!busy) free_cells[count++] = i;
	}
	if (count > 0) mouse_pos = free_cells[rand() % count];
}

void Init_Game(){
	snake_len = START_LEN;
	snake_body[0] = 2;
	snake_body[1] = 1;
	snake_body[2] = 0;
	
	current_dir = DIR_RIGHT;
	spawn_mouse();
}

// Опрос кнопок
void vTaskButtons(void *pvParameters) {
	DDRD &= ~((1 << DDD7) | (1 << DDD6) | (1 << DDD5) | (1 << DDD4));
	PORTD |= (1 << PORTD7) | (1 << PORTD6) | (1 << PORTD5) | (1 << PORTD4);
	
	uint8_t btn_pressed = 0;
	
	while(1) {
		if (!(PIND & (1 << PIND7))) btn_pressed = 1; // Вверх
		else if (!(PIND & (1 << PIND6))) btn_pressed = 2; // Вниз
		else if (!(PIND & (1 << PIND5))) btn_pressed = 3; // Влево
		else if (!(PIND & (1 << PIND4))) btn_pressed = 4; // Вправо
		
		if (btn_pressed != 0) {
			xQueueOverwrite(xQueueButtons, &btn_pressed);
			btn_pressed = 0;
			//vTaskDelay(pdMS_TO_TICKS(10)); // Антидребезг
		}
		vTaskDelay(pdMS_TO_TICKS(5));
	}
}

// Основной алгоритм игры
void vTaskGame(void *pvParameters) {
	Init_Game();
	
	uint8_t screen[TOTAL_CELLS];
	uint8_t received_btn;
	
	while(1) {
		// Забираем кнопку из очереди (если она есть)
		if (xQueueReceive(xQueueButtons, &received_btn, 0) == pdPASS) {
			if (received_btn == 1 && current_dir != DIR_DOWN)  current_dir = DIR_UP;
			if (received_btn == 2 && current_dir != DIR_UP)    current_dir = DIR_DOWN;
			if (received_btn == 3 && current_dir != DIR_RIGHT) current_dir = DIR_LEFT;
			if (received_btn == 4 && current_dir != DIR_LEFT)  current_dir = DIR_RIGHT;
		}
		
		// Шаг змейки
		uint8_t head_x = snake_body[0] % FIELD_WIDTH;
		uint8_t head_y = snake_body[0] / FIELD_WIDTH;
		
		if (current_dir == DIR_RIGHT) head_x = (head_x + 1) % FIELD_WIDTH;
		else if (current_dir == DIR_LEFT)  head_x = (head_x - 1 + FIELD_WIDTH) % FIELD_WIDTH;
		else if (current_dir == DIR_UP)    head_y = (head_y - 1 + 2) % 2;
		else if (current_dir == DIR_DOWN)  head_y = (head_y + 1) % 2;
		
		uint8_t new_head_pos = head_y * FIELD_WIDTH + head_x;
		
		// Столкновение
		for (uint8_t i = 0; i < snake_len - 1; i++) {
			if (snake_body[i] == new_head_pos) {
				for(uint8_t k=0; k<TOTAL_CELLS; k++) screen[k] = ' ';
				screen[5] = 'G'; screen[6] = 'A'; screen[7] = 'M'; screen[8] = 'E';
				screen[20] = 'O'; screen[21] = 'V'; screen[22] = 'E'; screen[23] = 'R';
				xQueueSend(xQueueDisplay, screen, portMAX_DELAY);
				vTaskDelay(2000);
				Init_Game();
				continue;
			}
		}
		
		// Сдвиг
		for (uint8_t i = snake_len - 1; i > 0; i--) {
			snake_body[i] = snake_body[i - 1];
		}
		snake_body[0] = new_head_pos;
		
		// Поедание мыши
		if (snake_body[0] == mouse_pos){
			if (snake_len < MAX_LEN) {
				snake_body[snake_len] = snake_body[snake_len - 1];
				snake_len++;
			}
			spawn_mouse();
		}
		
		// Отрисовка в буфер
		for(uint8_t i = 0; i < TOTAL_CELLS; i++) screen[i] = ' ';
		screen[mouse_pos] = '*';
		for(uint8_t i = 1; i < snake_len; i++) screen[snake_body[i]] = 'o';
		
		char head_char = '>';
		if (current_dir == DIR_LEFT)  head_char = '<';
		if (current_dir == DIR_UP)    head_char = '^';
		if (current_dir == DIR_DOWN)  head_char = 'v';
		screen[snake_body[0]] = head_char;
		
		// Отправляем массив в задачу LCD
		xQueueSend(xQueueDisplay, screen, portMAX_DELAY);
		
		// Скорость игры (задержка задачи)
		vTaskDelay(500);
	}
}

//  Вывод на LCD
void vTaskLCD(void *pvParameters) {
	LCD_Init();
	
	uint8_t screen[TOTAL_CELLS];
	
	while(1) {
		// Ждем массив от игры
		if (xQueueReceive(xQueueDisplay, screen, portMAX_DELAY) == pdPASS) {
			LCD_GoToXY(0, 0);
			for(uint8_t i = 0; i < FIELD_WIDTH; i++) LCD_WriteChar(screen[i]);
			
			LCD_GoToXY(1, 0);
			for(uint8_t i = FIELD_WIDTH; i < TOTAL_CELLS; i++) LCD_WriteChar(screen[i]);
		}
	}
}

int main(void)
{
	// Очередь кнопок
	xQueueButtons = xQueueCreate(1, sizeof(uint8_t));
	// Очередь экрана
	xQueueDisplay = xQueueCreate(1, sizeof(uint8_t) * TOTAL_CELLS);
	
	// Создаем задачи
	xTaskCreate(vTaskButtons, "Buttons", configMINIMAL_STACK_SIZE, NULL, tskIDLE_PRIORITY + 1, NULL);
	xTaskCreate(vTaskGame,    "Game",    configMINIMAL_STACK_SIZE * 2, NULL, tskIDLE_PRIORITY + 2, NULL);
	xTaskCreate(vTaskLCD,     "LCD",     configMINIMAL_STACK_SIZE * 2, NULL, tskIDLE_PRIORITY + 3, NULL);
	
	// Запуск ОС
	vTaskStartScheduler();
	
	while (1) {
	}
}