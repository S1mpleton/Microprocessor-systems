#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avr_ioport.h"
#include "avr_twi.h"
#include "hd44780.h"
#include "sim_avr.h"
#include "sim_elf.h"

static avr_t *make_board(const char *firmware_path, uint32_t clock_hz)
{
    elf_firmware_t firmware = {0};
    assert(elf_read_firmware(firmware_path, &firmware) == 0);
    avr_t *avr = avr_make_mcu_by_name("atmega32");
    assert(avr && avr_init(avr) == 0);
    avr_load_firmware(avr, &firmware);
    avr->frequency = clock_hz;
    return avr;
}

static avr_irq_t *pin(avr_t *avr, char port, unsigned number)
{
    avr_irq_t *irq = avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ(port), number);
    assert(irq);
    return irq;
}

static void run_ms(avr_t *avr, unsigned ms)
{
    avr_cycle_count_t until = avr->cycle + (uint64_t)avr->frequency * ms / 1000;
    while (avr->cycle < until) {
        int state = avr_run(avr);
        assert(state == cpu_Running || state == cpu_Sleeping);
    }
}

static void press(avr_t *avr, unsigned number)
{
    avr_raise_irq(pin(avr, 'D', number), 0);
    run_ms(avr, 25);
    avr_raise_irq(pin(avr, 'D', number), 1);
    run_ms(avr, 25);
}

static void connect_lcd(avr_t *avr, hd44780_t *lcd)
{
    hd44780_init(avr, lcd, 16, 2);
    for (unsigned i = 0; i < 4; ++i) {
        avr_connect_irq(pin(avr, 'A', i), lcd->irq + IRQ_HD44780_D4 + i);
    }
    avr_connect_irq(pin(avr, 'A', 4), lcd->irq + IRQ_HD44780_RS);
    avr_connect_irq(pin(avr, 'A', 5), lcd->irq + IRQ_HD44780_E);
}

static void expect_line(hd44780_t *lcd, unsigned row, const char *prefix)
{
    const char *line = (const char *)lcd->vram + row * 0x40;
    if (strncmp(line, prefix, strlen(prefix)) != 0) {
        fprintf(stderr, "LCD row %u expected '%s', got '%.*s'\n", row, prefix, 16, line);
        exit(EXIT_FAILURE);
    }
}

static void test_snake(avr_t *avr, const char *target)
{
    hd44780_t lcd = {0};
    connect_lcd(avr, &lcd);
    run_ms(avr, 70);
    assert(lcd.vram[1] == 'o' && lcd.vram[2] == '>');
    press(avr, 7);
    run_ms(avr, 200);
    assert(lcd.vram[2] == '>');
    run_ms(avr, 175);
    assert(lcd.vram[2] == 'o' && lcd.vram[0x42] == '^');
    press(avr, 4);
    run_ms(avr, 410);
    assert(lcd.vram[0x43] == '>');
    // Allow the RTOS tick rounding and the last LCD refresh to finish.
    run_ms(avr, 13 * 420 + 25);
    assert(lcd.vram[0x40] == '>' && lcd.vram[0x4f] == 'o');
    printf("PASS %s (LCD, timed moves from buttons and edge wrap)\n", target);
}

typedef struct {
    avr_irq_t *twi_input;
    avr_irq_t *alert_pin;
    uint8_t address;
    uint8_t selected;
    uint8_t reg;
    uint8_t index;
    uint16_t registers[4];
    bool online;
    bool alert;
    bool wait_for_low;
} Sensor;

static void set_alert(Sensor *sensor, bool active)
{
    sensor->alert = active;
    avr_raise_irq(sensor->alert_pin, !active);
}

static void sensor_temperature(Sensor *sensor, int16_t sixteenths)
{
    int16_t raw = sixteenths * 16;
    sensor->registers[0] = (uint16_t)raw;
    bool hot = raw >= (int16_t)sensor->registers[3];
    bool cold = raw < (int16_t)sensor->registers[2];

    if (sensor->registers[1] & 0x02) {
        if (!sensor->alert && ((!sensor->wait_for_low && hot) || (sensor->wait_for_low && cold))) {
            set_alert(sensor, true);
            sensor->wait_for_low = !sensor->wait_for_low;
        }
    } else if (hot || cold) {
        set_alert(sensor, hot);
    }
}

static void sensor_exchange(avr_irq_t *irq, uint32_t value, void *data)
{
    (void)irq;
    Sensor *sensor = data;
    avr_twi_msg_irq_t packet;
    packet.u.v = value;
    avr_twi_msg_t msg = packet.u.twi;

    if (msg.msg & TWI_COND_START) {
        sensor->index = 0;
        sensor->selected = 0;
        if (sensor->online && (msg.addr & 0xfe) == sensor->address) {
            sensor->selected = msg.addr;
            avr_raise_irq(sensor->twi_input, avr_twi_irq_msg(TWI_COND_ACK, msg.addr, 1));
        }
    }
    if (msg.msg & TWI_COND_STOP) {
        sensor->selected = 0;
    }
    if (!sensor->selected) {
        return;
    }
    if (msg.msg & TWI_COND_WRITE) {
        avr_raise_irq(sensor->twi_input, avr_twi_irq_msg(TWI_COND_ACK, msg.addr, 1));
        if (sensor->index++ == 0) {
            sensor->reg = msg.data & 3;
        } else if (sensor->reg == 1) {
            sensor->registers[1] = msg.data;
        } else if (sensor->index == 2) {
            sensor->registers[sensor->reg] = (uint16_t)msg.data << 8;
        } else {
            sensor->registers[sensor->reg] |= msg.data;
        }
    }
    if (msg.msg & TWI_COND_READ) {
        assert(sensor->reg == 0 && sensor->index <= 1);
        assert(((msg.msg & TWI_COND_ACK) != 0) == (sensor->index == 0));
        uint8_t byte = sensor->registers[0] >> (sensor->index++ == 0 ? 8 : 0);
        avr_raise_irq(sensor->twi_input, avr_twi_irq_msg(TWI_COND_READ, msg.addr, byte));
        if (sensor->registers[1] & 0x02) {
            set_alert(sensor, false);
        }
    }
}

static void expect_cooling(avr_t *avr, bool active)
{
    avr_ioport_state_t port = {0};
    assert(avr_ioctl(avr, AVR_IOCTL_IOPORT_GETSTATE('B'), &port) == 0);
    assert(port.ddr == 0xff && port.port == (active ? 0x00 : 0xff));
}

static void test_thermostat(avr_t *avr, unsigned variant, unsigned group)
{
    hd44780_t lcd = {0};
    connect_lcd(avr, &lcd);
    Sensor sensor = {
        .twi_input = avr_io_getirq(avr, AVR_IOCTL_TWI_GETIRQ(0), TWI_IRQ_INPUT),
        .alert_pin = pin(avr, 'D', 2),
        .address = 0x90 | ((group & 7) << 1),
        .registers = {0, 0, 75 << 8, 80 << 8},
        .online = true
    };
    avr_irq_t *output = avr_io_getirq(avr, AVR_IOCTL_TWI_GETIRQ(0), TWI_IRQ_OUTPUT);
    assert(output && sensor.twi_input);
    avr_irq_register_notify(output, sensor_exchange, &sensor);

    const uint8_t config[] = {0x00, 0x02, 0x20, 0x22, 0x40};
    const int16_t temperatures[] = {-8, -8, -4, -4, -2};
    const char *negative[] = {"T:-0.5C OFF", "T:-0.5C OFF", "T:-0.25C OFF", "T:-0.25C OFF", "T:-0.125C OFF"};
    sensor_temperature(&sensor, temperatures[variant - 1]);
    run_ms(avr, 200);
    expect_line(&lcd, 0, negative[variant - 1]);
    expect_line(&lcd, 1, "L:30 C H:32 C");
    assert(sensor.registers[1] == config[variant - 1]);
    assert(sensor.registers[2] == (30 << 8) && sensor.registers[3] == (32 << 8));
    expect_cooling(avr, false);

    // An alert persists when temperature returns to the band before a read.
    sensor_temperature(&sensor, 33 * 16);
    sensor_temperature(&sensor, 31 * 16);
    run_ms(avr, 130);
    expect_cooling(avr, true);
    run_ms(avr, 130);
    expect_cooling(avr, true);
    sensor_temperature(&sensor, 29 * 16);
    sensor_temperature(&sensor, 31 * 16);
    run_ms(avr, 130);
    expect_cooling(avr, false);

    sensor_temperature(&sensor, 33 * 16);
    run_ms(avr, 130);
    expect_cooling(avr, true);
    sensor.online = false;
    run_ms(avr, 130);
    expect_line(&lcd, 0, "TCN75A I2C error");
    expect_cooling(avr, false);
    sensor.online = true;
    sensor_temperature(&sensor, temperatures[variant - 1]);
    run_ms(avr, 130);
    expect_line(&lcd, 0, negative[variant - 1]);

    printf("PASS lab10 variant %u (I2C, temperature, hysteresis and recovery)\n", variant);
}

int main(int argc, char **argv)
{
    assert(argc >= 3);
    bool thermostat = strcmp(argv[1], "lab10") == 0;
    if (thermostat) {
        assert(argc == 6);
        unsigned variant = (unsigned)atoi(argv[3]);
        assert(variant >= 1 && variant <= 5);
        test_thermostat(make_board(argv[2], (uint32_t)atol(argv[5])),
                        variant, (unsigned)atoi(argv[4]));
    } else {
        test_snake(make_board(argv[2], 1000000), argv[1]);
    }
}
