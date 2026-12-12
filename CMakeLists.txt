cmake_minimum_required(VERSION 3.20)

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR avr)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
if(NOT DEFINED CMAKE_C_COMPILER AND NOT CMAKE_TOOLCHAIN_FILE)
    find_program(CMAKE_C_COMPILER avr-gcc REQUIRED)
endif()

project(AVRLabs LANGUAGES C)
find_program(AVR_OBJCOPY avr-objcopy REQUIRED)
find_program(AVR_SIZE avr-size REQUIRED)

set(LAB_CPU_HZ 1000000 CACHE STRING "CPU clock in Hz for labs 8 and 9")
set(LAB10_CPU_HZ 8000000 CACHE STRING "CPU clock in Hz for lab 10")
set(LAB8_TEAM 2 CACHE STRING "Timer prescaler table team (1-5)")
set(LAB10_VARIANT 2 CACHE STRING "TCN75A mode and resolution variant (1-5)")
set(LAB10_GROUP 8 CACHE STRING "TCN75A group number for address bits A2:A0")

function(add_firmware target cpu_hz)
    add_executable(${target} ${ARGN})
    set_target_properties(${target} PROPERTIES SUFFIX ".elf")
    target_compile_features(${target} PRIVATE c_std_99)
    target_compile_definitions(${target} PRIVATE F_CPU=${cpu_hz}UL)
    target_compile_options(${target} PRIVATE
        -mmcu=atmega32a -Os -Wall -Wextra -ffunction-sections -fdata-sections
    )
    target_link_options(${target} PRIVATE -mmcu=atmega32a -Wl,--gc-sections)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${AVR_OBJCOPY}" -O ihex -R .eeprom
            "$<TARGET_FILE:${target}>" "$<TARGET_FILE_DIR:${target}>/${target}.hex"
        COMMAND "${AVR_SIZE}" "$<TARGET_FILE:${target}>"
        VERBATIM
    )
endfunction()

function(add_timer_firmware target source)
    add_firmware(${target} ${LAB_CPU_HZ} lab8/${source})
    target_compile_definitions(${target} PRIVATE LAB8_TEAM=${LAB8_TEAM})
endfunction()

add_timer_firmware(lab8_fast fast_pwm.c)
add_timer_firmware(lab8_phase phase_pwm.c)
add_timer_firmware(lab8_normal normal_pwm.c)
add_timer_firmware(lab8_ctc main.c)

add_firmware(lab9 ${LAB_CPU_HZ} lab9/main.c)

set(RTOS_PROJECT lab9/freertos/GccApplication1/GccApplication1)
set(RTOS_DIR ${RTOS_PROJECT}/FreeRTOS)
set(RTOS_PORT ${RTOS_DIR}/portable/GCC/ATMega323)
add_firmware(lab9_freertos ${LAB_CPU_HZ}
    ${RTOS_PROJECT}/main.c
    ${RTOS_DIR}/tasks.c
    ${RTOS_DIR}/queue.c
    ${RTOS_DIR}/list.c
    ${RTOS_PORT}/port.c
    ${RTOS_DIR}/portable/MemMang/heap_4.c
)
target_include_directories(lab9_freertos PRIVATE ${RTOS_DIR} ${RTOS_DIR}/include ${RTOS_PORT})

function(add_thermostat_firmware target variant)
    add_firmware(${target} ${LAB10_CPU_HZ} lab10/main.c)
    target_compile_definitions(${target} PRIVATE LAB10_VARIANT=${variant} LAB10_GROUP=${LAB10_GROUP})
endfunction()

add_thermostat_firmware(lab10 ${LAB10_VARIANT})
add_thermostat_firmware(lab10_comparator 1)
add_thermostat_firmware(lab10_interrupt 2)
