#define F_CPU 8000000UL
#include <avr/io.h>
#include <util/delay.h>
#include <stdint.h>
#include <avr/interrupt.h> // Подключаем библиотеку для работы с прерываниями (ISR, sei)

#define GROUP_NUMBER 8

// Interrupt, 9-bit
// Bit 1 = 1 (Interrupt mode), Bit 0 = 0 (Continuous conversion)
#define TCN75_CONFIG 0x02

#define TEMP_HIGH_LIMIT 32
#define TEMP_LOW_LIMIT  30

// --- LCD ---
#define LCD_PORT PORTA
#define LCD_RS (1<<4)
#define LCD_E  (1<<5)
#define LCD_MASK 0xC0

#define TCN75_ADDR (0x90 | (GROUP_NUMBER << 1))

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

void LCD_Clear() {
	LCDWriteBit(0, 0x01);
	_delay_ms(2);
}

void LCD_GoToXY(uint8_t row, uint8_t col) {
	uint8_t addr = (row == 0) ? 0x00 : 0x40;
	addr += col;
	LCDWriteBit(0, 0x80 | addr);
}

void LCD_WriteChar(char c) {
	LCDWriteBit(1, c);
}

void LCD_WriteStr(char *str) {
	while(*str) LCD_WriteChar(*str++);
}

void LCD_WriteTemp(int16_t num) {
	char buf[8];
	uint8_t i = 0;
	if (num < 0) {
		LCD_WriteChar('-');
		num = -num;
	}
	if (num == 0) {
		LCD_WriteChar('0');
		return;
	}
	if(num&1) buf[0]='5'; else buf[0] = '0';
	i=2;
	buf[1]='.';
	num >>= 1;
	while (num > 0) {
		
		buf[i++] = '0' + (num % 10);
		num /= 10;
		
	}
	while (i > 0) {
		LCD_WriteChar(buf[--i]);
	}
}


void LCD_WriteInt(int16_t num) {
	char buf[8];
	uint8_t i = 0;
	if (num < 0) {
		LCD_WriteChar('-');
		num = -num;
	}
	if (num == 0) {
		LCD_WriteChar('0');
		return;
	}
	while (num > 0) {
		buf[i++] = '0' + (num % 10);
		num /= 10;
	}
	while (i > 0) {
		LCD_WriteChar(buf[--i]);
	}
}

// --- TWI (I2C) ---
void TWI_Init(void) {
	TWBR = 32; // 100 кГц при 8 МГц
	TWSR = 0;  // Предделитель 1
	TWCR = (1 << TWEN);
}

void TWI_Start(void) {
	TWCR = (1 << TWSTA) | (1 << TWEN) | (1 << TWINT);
	while (!(TWCR & (1 << TWINT)));
}

void TWI_Stop(void) {
	TWCR = (1 << TWSTO) | (1 << TWEN) | (1 << TWINT);
	while (TWCR & (1 << TWSTO));
}

void TWI_Write(uint8_t data) {
	TWDR = data;
	TWCR = (1 << TWEN) | (1 << TWINT);
	while (!(TWCR & (1 << TWINT)));
}

uint8_t TWI_Read(uint8_t ack) {
	if (ack) TWCR = (1 << TWEN) | (1 << TWINT) | (1 << TWEA);
	else     TWCR = (1 << TWEN) | (1 << TWINT);
	while (!(TWCR & (1 << TWINT)));
	return TWDR;
}

// --- TCN75A ---
void TCN75_SetConfig(uint8_t config) {
	TWI_Start();
	TWI_Write(TCN75_ADDR | 0);
	TWI_Write(0x01);
	TWI_Write(config);
	TWI_Stop();
}

void TCN75_SetLimit(uint8_t pointer, int8_t temp) {
	uint16_t data = temp << 8;
	TWI_Start();
	TWI_Write(TCN75_ADDR | 0);
	TWI_Write(pointer);
	TWI_Write(data >> 8);
	TWI_Write(data & 0xFF);
	TWI_Stop();
}

int16_t TCN75_ReadTemp(void) {
	uint16_t temp_data;
	TWI_Start();
	TWI_Write(TCN75_ADDR | 0);
	TWI_Write(0x00);
	TWI_Start();
	TWI_Write(TCN75_ADDR | 1);
	uint8_t msb = TWI_Read(1);
	uint8_t lsb = TWI_Read(0);
	TWI_Stop();
	temp_data = (msb << 8) | lsb;
	return (int16_t)(temp_data >> 7);
}

// --- Глобальные переменные и прерывания ---
volatile uint8_t alert_flag = 0;

// Обработчик прерывания INT0
ISR(INT0_vect) {
	alert_flag = 1; // Устанавливаем флаг при срабатывании ALERT
}

uint8_t TCN75_ReadReg(uint8_t pointer) {
	uint8_t data;
	TWI_Start(); 
	TWI_Write(TCN75_ADDR | 0);
	 TWI_Write(pointer);
	TWI_Start(); 
	TWI_Write(TCN75_ADDR | 1);
	data = TWI_Read(0); 
	TWI_Stop();
	return data;
}

int main(void) {
	LCD_Init();
	TWI_Init();
	
	TCN75_SetConfig(TCN75_CONFIG);
	TCN75_SetLimit(0x03, TEMP_HIGH_LIMIT);
	TCN75_SetLimit(0x02, TEMP_LOW_LIMIT);
	


	LCD_Clear();
	
	DDRD &= ~(1 << PD2);
	PORTD |= (1 << PD2);
	MCUCR = (1 << ISC01);
	GICR = (1 << INT0);
	sei();
	
	DDRC = 0x00; //DDRB = 0xff;
	DDRB = 0xff;
	//alert_flag = 1;
	while (1) {
		int16_t current_temp = TCN75_ReadTemp();
		
		LCD_GoToXY(0, 0);
		LCD_WriteStr("Temp: ");
		LCD_WriteTemp(current_temp);
		LCD_WriteStr(" C   ");
		
		LCD_GoToXY(1, 0);
		LCD_WriteStr("L:");
		LCD_WriteInt(TEMP_LOW_LIMIT);
		LCD_WriteStr(" H:");
		LCD_WriteInt(TEMP_HIGH_LIMIT);
		
		//PORTB = PINC;
		
		if (alert_flag) {
			//PORTB = 0x10;
			alert_flag = 0;
			_delay_ms(100);
			LCD_GoToXY(1, 0);
			LCD_WriteStr("!!! ALARM !!!   ");
			PORTB = ~PORTB;
			//_delay_ms(1000);
		}
			// ---  Проверяем, отозвался ли датчик ---
			uint8_t cfg_read = TCN75_ReadReg(0x01);
			uint8_t tset_read = TCN75_ReadReg(0x03);
			
			//LCD_Clear();
			//LCD_GoToXY(0, 0);
			if (cfg_read == 0x02 && tset_read == TEMP_HIGH_LIMIT) {
				LCD_WriteStr(" OK  ");
				} else {
				// Если адрес неверный, датчик вернет заводские настройки (0x00 и 80)
				LCD_WriteStr(" ERR  ");
			}
				//TWI_Init();

				//TCN75_SetConfig(TCN75_CONFIG);
				//TCN75_SetLimit(0x03, TEMP_HIGH_LIMIT);
				//TCN75_SetLimit(0x02, TEMP_LOW_LIMIT);
			// ----------------------------------------------------
		_delay_ms(100);
	}
}