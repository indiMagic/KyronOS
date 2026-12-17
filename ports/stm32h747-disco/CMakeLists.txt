cmake_minimum_required(VERSION 3.22)
project(kyronos C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32h747_cm7_ram.ld)

add_executable(kyronos
    src/main.c
    src/board.c
    src/stm32h7xx_it.c
    vendor/startup/startup_stm32h747xx.s
    vendor/startup/system_stm32h7xx.c
    vendor/hal/src/stm32h7xx_hal.c
    vendor/hal/src/stm32h7xx_hal_cortex.c
    vendor/hal/src/stm32h7xx_hal_gpio.c
    vendor/hal/src/stm32h7xx_hal_pwr.c
    vendor/hal/src/stm32h7xx_hal_pwr_ex.c
    vendor/hal/src/stm32h7xx_hal_rcc.c
    vendor/hal/src/stm32h7xx_hal_rcc_ex.c
    vendor/hal/src/stm32h7xx_hal_uart.c
    vendor/hal/src/stm32h7xx_hal_uart_ex.c
)
set_target_properties(kyronos PROPERTIES SUFFIX ".elf" LINK_DEPENDS ${LINKER_SCRIPT})

target_include_directories(kyronos PRIVATE src)
target_include_directories(kyronos SYSTEM PRIVATE
    vendor/cmsis/include
    vendor/cmsis/device
    vendor/hal/inc
)
target_compile_definitions(kyronos PRIVATE STM32H747xx CORE_CM7 USE_HAL_DRIVER)

set(CPU_FLAGS -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)
target_compile_options(kyronos PRIVATE
    ${CPU_FLAGS} -g3 -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra>
    $<$<CONFIG:Debug>:-Og>
    $<$<CONFIG:Release>:-O2>
)
target_link_options(kyronos PRIVATE
    ${CPU_FLAGS} -T${LINKER_SCRIPT} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections -Wl,-Map=kyronos.map -Wl,--print-memory-usage -Wl,--no-warn-rwx-segments
)
