/*
 * GccApplication1.c
 *
 * Created: 13.10.2026
 * Author : atyti & AI
 */ 

#include <avr/io.h>
#include <stdint.h>
#include <util/delay.h>
#include <avr/interrupt.h>
#include <stdlib.h>

#define LCD_PORT PORTA
#define LCD_RS (1<<4)
#define LCD_E (1<<5)
#define LCD_MASK 0xC0 

#define MAX_LEN 12         // Уменьшено для играбельности на 2 строках
#define TOTAL_CELLS 32     // 16x2 дисплей
#define FIELD_WIDTH 16
#define START_LEN 1
#define START_SPEED 410
#define SPEED_CHANGE 60
#define SPEED_LIMIT 100

// Перечисление для направлений
typedef enum { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT } Direction;

volatile uint8_t mouse_pos;
volatile uint8_t snake_len;
volatile uint8_t snake_speed;

// Массив для хранения позиций тела змейки: [0] - голова, [1] - шея и т.д.
volatile uint8_t snake_body[MAX_LEN];
volatile Direction current_dir;
volatile Direction next_dir; // Чтобы избежать быстрого нажатия "назад" в один такт

typedef enum _LCDRegistr {
	LCD_IR = 0,
	LCD_DR = 1
} _LCDRegistr;

// --- ДРАЙВЕР LCD ---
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

void LCD_WriteStr(char *str){
	while(*str) LCD_WriteChar(*str++);
}

void LCD_WriteInt(uint8_t num){
	char buf[4];
	if (num >= 100) {
		buf[0] = '0' + num / 100;
		buf[1] = '0' + (num / 10) % 10;
		buf[2] = '0' + num % 10;
		buf[3] = 0;
	} else if (num >= 10) {
		buf[0] = '0' + num / 10;
		buf[1] = '0' + num % 10;
		buf[2] = 0;
	} else {
		buf[0] = '0' + num;
		buf[1] = 0;
	}
	LCD_WriteStr(buf);
}

// --- ИНИЦИАЛИЗАЦИЯ КНОПОК И ТАЙМЕРА ---
void Buttons_Init(void) {
	DDRD &= ~((1 << DDD7) | (1 << DDD6) | (1 << DDD5) | (1 << DDD4));
	PORTD |= (1 << PORTD7) | (1 << PORTD6) | (1 << PORTD5) | (1 << PORTD4);
}

uint8_t Get_Pressed_Button(void) {
	if (!(PIND & (1 << PIND7))) return 1; // Вверх
	if (!(PIND & (1 << PIND6))) return 2; // Вниз
	if (!(PIND & (1 << PIND5))) return 3; // Влево
	if (!(PIND & (1 << PIND4))) return 4; // Вправо
	return 0;
}

void Timer1_Init(){
	TCCR1B |= (1 << WGM12); 
	TCCR1B |= (1 << CS12) | (1 << CS10); // Предскалер 1024
	OCR1A = START_SPEED; 
	TIMSK |= (1 << OCIE1A);
	sei();
}

// --- ЛОГИКА ИГРЫ ---
void spawn_mouse(){
	uint8_t free_cells[TOTAL_CELLS];
	uint8_t count = 0;
	
	for(uint8_t i = 0; i < TOTAL_CELLS; i++){
		uint8_t busy = 0;
		for (uint8_t j = 0; j < snake_len; j++) {
			if (snake_body[j] == i) {
				busy = 1;
				break;
			}
		}
		if(!busy){
			free_cells[count++] = i;
		}
	}
	if (count > 0){
		mouse_pos = free_cells[rand() % count];
	}
}

void Init_Game(){
	snake_len = START_LEN;
	// Начальное положение: голова на (2,0), тело уходит влево
	snake_body[0] = 2; 
	snake_body[1] = 1;
	snake_body[2] = 0;
	
	current_dir = DIR_RIGHT;
	next_dir = DIR_RIGHT;
	
	spawn_mouse();
}

void Draw_game(){
	// Буфер экрана 16x2 для устранения мерцания дисплея
	char screen[TOTAL_CELLS];
	for(uint8_t i = 0; i < TOTAL_CELLS; i++) screen[i] = ' ';
	
	// Отрисовка мыши
	screen[mouse_pos] = '*';
	
	// Отрисовка тела змейки
	for(uint8_t i = 1; i < snake_len; i++) {
		screen[snake_body[i]] = 'o';
	}
	
	// Отрисовка головы в зависимости от направления
	char head_char = '>';
	if (current_dir == DIR_LEFT)  head_char = '<';
	if (current_dir == DIR_UP)    head_char = '^';
	if (current_dir == DIR_DOWN)  head_char = 'v';
	screen[snake_body[0]] = head_char;
	
	// Вывод первой строки
	LCD_GoToXY(0, 0);
	for(uint8_t i = 0; i < FIELD_WIDTH; i++) LCD_WriteChar(screen[i]);
	
	// Вывод второй строки
	LCD_GoToXY(1, 0);
	for(uint8_t i = FIELD_WIDTH; i < TOTAL_CELLS; i++) LCD_WriteChar(screen[i]);
}

void move_snake(){
	current_dir = next_dir;
	
	// Вычисляем текущие X и Y головы
	uint8_t head_x = snake_body[0] % FIELD_WIDTH;
	uint8_t head_y = snake_body[0] / FIELD_WIDTH;
	
	// Считаем новые координаты с учетом прохода сквозь стены (Тор)
	if (current_dir == DIR_RIGHT) head_x = (head_x + 1) % FIELD_WIDTH;
	else if (current_dir == DIR_LEFT)  head_x = (head_x - 1 + FIELD_WIDTH) % FIELD_WIDTH;
	else if (current_dir == DIR_UP)    head_y = (head_y - 1 + 2) % 2;
	else if (current_dir == DIR_DOWN)  head_y = (head_y + 1) % 2;
	
	uint8_t new_head_pos = head_y * FIELD_WIDTH + head_x;
	
	// ПРОВЕРКА НА СТОЛКНОВЕНИЕ С ХВОСТОМ (Проигрыш)
	// (Проверяем до len-1, так как кончик хвоста сдвинется, если мы не съели мышь)
	for (uint8_t i = 0; i < snake_len - 1; i++) {
		if (snake_body[i] == new_head_pos) {
			// Game Over: мигаем экраном и сбрасываем игру
			LCD_Clear();
			LCD_GoToXY(0, 4);
			LCD_WriteStr("GAME OVER!");
			_delay_ms(1500);
			Init_Game();
			return;
		}
	}
	
	// Сдвиг тела змейки
	for (uint8_t i = snake_len - 1; i > 0; i--) {
		snake_body[i] = snake_body[i - 1];
	}
	snake_body[0] = new_head_pos;
	
	// Проверка на поедание мыши
	if (snake_body[0] == mouse_pos){
		if (snake_len < MAX_LEN) {
			// Увеличиваем хвост: дублируем последний элемент на этот такт
			snake_body[snake_len] = snake_body[snake_len - 1];
			snake_len++;
		}
		spawn_mouse();
	}
}

void check_max_len(){
	if (snake_len == MAX_LEN){
		// Выигрыш уровня
		LCD_Clear();
		LCD_GoToXY(0, 3);
		LCD_WriteStr("NEXT LEVEL!");
		_delay_ms(1500);
		
		if (OCR1A > SPEED_CHANGE + SPEED_LIMIT){
			snake_speed++;
			OCR1A -= SPEED_CHANGE; // Ускоряем таймер
		}
		Init_Game();
	}
}

int main(void)
{
	LCD_Init();
	Buttons_Init();
	Init_Game();
	Timer1_Init();
	
	Draw_game();
	
	while (1) 
	{
		uint8_t btn = Get_Pressed_Button();
		
		if (btn != 0) {
			// Меняем направление, запрещая разворот на 180 градусов
			//if (btn == 1 && current_dir != DIR_DOWN)  next_dir = DIR_UP;
			//if (btn == 2 && current_dir != DIR_UP)    next_dir = DIR_DOWN;
			//if (btn == 3 && current_dir != DIR_RIGHT) next_dir = DIR_LEFT;
			//if (btn == 4 && current_dir != DIR_LEFT)  next_dir = DIR_RIGHT;
			if (btn == 1)  next_dir = DIR_UP;
			if (btn == 2)    next_dir = DIR_DOWN;
			if (btn == 3) next_dir = DIR_LEFT;
			if (btn == 4)  next_dir = DIR_RIGHT;
			_delay_ms(1); // Антидребезг контактов
		}
	}
}

ISR(TIMER1_COMPA_vect){
	move_snake();
	check_max_len();
	Draw_game();
}