/*
* GccApplication1.c
 *
 * Created: 10.09.2026 14:25:42
 * Author : student
 */

#include <avr/io.h>
#include <avr/interrupt.h>


//#define MODE_NORMAL
//#define MODE_FastPWM
//#define MODE_CorrectPWM
#define MODE_CTC

#ifdef MODE_NORMAL
static void initTimer();
#endif

#if defined(MODE_FastPWM) || defined(MODE_CorrectPWM) || defined(MODE_CTC)
static void initHardwarePWM();
#endif
static void initButton();

int main(void)
{
#if defined(MODE_FastPWM) || defined(MODE_CorrectPWM) || defined(MODE_CTC)
    initHardwarePWM();
#endif
#ifdef MODE_NORMAL
    initTimer();
#endif
    initButton();
    while(1){

    }

}
#if defined(MODE_FastPWM) || defined(MODE_CorrectPWM) || defined(MODE_CTC)
static void initHardwarePWM()
{
    // 1. Настраиваем пин PD7 (OC2) на ВЫХОД. Туда пойдет аппаратный ШИМ
    DDRB |= (1 << 3);

    TCNT0 = 0x00;
    OCR0 = 50; // Начальная скважность 50%

    // 2. Настраиваем регистр управления TCCR2 (БЕЗ ОПЕРАТОРА |=)
#ifdef MODE_FastPWM
    TCCR0 = (1 << WGM01) | (1 << WGM00) |  // Включаем режим Fast PWM (WGM2=11)
            (1 << COM01) |                 // Неинвертированный ШИМ: очищать OC2 при совпадении, устанавливать при переполнении
            (1 << CS02);                   // Предделитель частоты /64 (для Таймера 2 бит CS22 равен делительской частоте 64)
#endif
#ifdef MODE_CorrectPWM
    // WGM20 = Phase Correct PWM (WGM21 остается в 0)
    // COM21 = Аппаратный вывод (Clear OC2 on Compare Match when up-counting)
    // CS22+CS21 = Делитель частоты /256
    TCCR0 = (1 << WGM00) | (1 << COM01) | (1 << CS02)
        //| (1 << CS01)
    ;
#endif
#ifdef MODE_CTC
    // WGM21 = Режим CTC (WGM20 остается в 0)
    // COM20 = Аппаратно инвертировать (Toggle) пин OC2 при каждом совпадении
    // CS22+CS21 = Делитель частоты /256
    TCCR0 = (1 << WGM01) | (1 << COM00) | (1 << CS02) | (1 << CS01);

    // ЕБАНЫЙ РОТ ЭТОГО ПРОТЕУСА 9.1 МАТЬ ШЛЮХА ЕБАНЫЙ ТАЙМЕР 0 НИХУИЩЕ НЕ ГЕНЕРИРУЕТ ИЗЗА ОШИБОК
    DDRD |= (1 << PD7);
    TCNT2 = 0x00;
    OCR2 = 50;
    TCCR2 = (1 << WGM21) | (1 << COM20) | (1 << CS22) | (1 << CS21); // Для Т2 делитель 256 — это CS22+CS21

#endif

}
#endif

#ifdef MODE_NORMAL
void initTimer()
{
    DDRB=0xff;
    PORTB=0XFF;
    TCNT2=0X00;
    OCR2=5;
    TIMSK=(1<<TOIE2)|(1<<OCIE2);

    TCCR2 |= (1<<CS22);
    sei();

}
#endif

void initButton()
{

    DDRD &= ~((1<<2) | (1<<3));

    PORTD |= (1<<2)| (1<<3);
    MCUCR |= (1<<ISC01)| (1<<ISC11);
    MCUCR &= ~((1<<ISC00)| (1<<ISC10));
    GICR |= (1<<INT0)| (1<<INT1);
    sei();

}

#ifdef MODE_NORMAL
ISR(TIMER2_OVF_vect)
{
    // asm volatile("inc r20");
    PORTB&=~(1<<2);
}

ISR(TIMER2_COMP_vect)
{
    // asm volatile("inc r21");
    PORTB|=(1<<2);
}
#endif

#ifdef MODE_NORMAL
    #define OCR_N OCR2
#else
    #define OCR_N OCR0
#endif


ISR(INT0_vect){ // +
    OCR_N++;
}

ISR(INT1_vect){ //-
    OCR_N--;
}
