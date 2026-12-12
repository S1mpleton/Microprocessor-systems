cmake_minimum_required(VERSION 3.20)

# 1. ОБЯЗАТЕЛЬНО ДЛЯ КРОСС-КОМПИЛЯЦИИ (отключает специфичные для хоста флаги вроде --dependency-file)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR avr)

project(AVRlabs C)

# 2. Настройки компилятора AVR
set(CMAKE_C_COMPILER C:/avr-gcc-15.2.0-x64-windows/bin/avr-gcc.exe)
set(CMAKE_OBJCOPY C:/avr-gcc-15.2.0-x64-windows/bin/avr-objcopy.exe)
set(CMAKE_SIZE C:/avr-gcc-15.2.0-x64-windows/bin/avr-size.exe)

# 3. Параметры микроконтроллера
set(MCU atmega32a)
set(F_CPU 1000000UL)

# 4. Флаги компиляции и линковки
add_compile_options(-mmcu=${MCU} -DF_CPU=${F_CPU} -Os -Wall -gdwarf-2)
add_link_options(-mmcu=${MCU})

# 5. Главный исполняемый файл
add_executable(AVRlabs.elf main.c)

# 6. Создание HEX-файла для симулятора
add_custom_command(TARGET AVRlabs.elf POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O ihex -R .eeprom AVRlabs.elf AVRlabs.hex
        COMMAND ${CMAKE_SIZE}  AVRlabs.elf
        COMMENT "Generating HEX file and printing memory usage..."
)
