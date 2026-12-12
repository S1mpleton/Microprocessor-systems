# Микропроцессорные системы

Лабораторные работы для ATmega32A.

| Работа | Папка | Прошивки |
| --- | --- | --- |
| №8. Режимы таймера-счётчика | [lab8](lab8/README.md) | `lab8_fast`, `lab8_phase`, `lab8_normal`, `lab8_ctc` |
| №9. Змейка на ЖКИ | [lab9](lab9/README.md) | `lab9` |
| №10. Терморегулятор TCN75A | [lab10](lab10/README.md) | `lab10`, `lab10_comparator`, `lab10_interrupt` |
| №11. Змейка на ЖКИ с FreeRTOS | [lab11](lab11/README.md) | `lab11` |

Внутри презентаций эти задания обозначены номерами 2, 3, 4 и 5. Общие модули для ЖКИ и змейки находятся в `common/`.

## Сборка

Нужны CMake 3.20 или новее и доступные в `PATH` инструменты `avr-gcc`, `avr-objcopy` и `avr-size`. В Debian и Ubuntu они входят в пакеты `cmake`, `gcc-avr`, `binutils-avr` и `avr-libc`. Команды выполняются из корня репозитория.

```sh
cmake -S . -B build
cmake --build build --parallel
```

Файлы `.elf` и `.hex` появятся в `build/`. По умолчанию №8, №9 и №11 используют частоту 1 МГц, а №10 — 8 МГц. Параметры `LAB_CPU_HZ` и `LAB10_CPU_HZ` должны соответствовать частоте на стенде или в симуляторе.

## Проверки

`tests/run.sh` проверяет четыре режима Timer0 для всех пяти команд в AVR8js, правила змейки на хосте и работу прошивок №9, №10 и №11 в simavr. Для AVR8js нужны Node.js 20.19 или новее и npm. Для simavr нужны компилятор C для хоста, `make`, `pkg-config` и библиотека разработки `libelf`. Проверки simavr выполнены на ревизии `13d4ed32433ad7a37bb757b7e0f7dbb5373396c0` проекта [simavr](https://github.com/buserror/simavr).

```sh
npm ci --prefix tests --ignore-scripts
make -C /path/to/simavr/simavr
bash tests/run.sh /path/to/simavr
```

Результаты симуляции сохраняются в `build-tests/`. Осциллограммы №8 собраны из записанных переключений выводов ATmega32A в AVR8js. Исходные данные для рисунка находятся в `build-tests/oscillograms/`.

```sh
python3 tests/plot_timer0.py build-tests/oscillograms lab8/oscillograms.png
```

Для построения рисунка нужен Matplotlib.
