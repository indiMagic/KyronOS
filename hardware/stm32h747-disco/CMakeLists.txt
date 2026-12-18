cmake_minimum_required(VERSION 3.22)
project(embrinos C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# EMBRIN_XIP: run in place from internal flash (flash-xip.ps1) instead of from RAM (run-ram.ps1).
option(EMBRIN_XIP "Link the kernel to run from internal flash" OFF)
if(EMBRIN_XIP)
    set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32h747_cm7_flash.ld)
else()
    set(LINKER_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/linker/stm32h747_cm7_ram.ld)
endif()

add_executable(embrinos
    src/main.c
    src/board.c
    src/stm32h7xx_it.c
    src/port_stm32.c
    src/sdram.c
    ../../kernel/supervisor.c
    ../../kernel/pod_image.c
    ../../kernel/os/os_freertos.c
    ../../kernel/services/kgate/kgate.c
    ../../kernel/services/graphics/graphics.c
    ../../kernel/services/graphics/font/inter.c
    ../../kernel/services/home/home.c
    src/display.c
    src/console.c
    src/flash.c
    src/media.c
    src/audio.c
    src/ethernet.c
    src/netsock.c
    src/random.c
    vendor/ethernet/lan8742/lan8742.c
    vendor/hal/src/stm32h7xx_hal_eth.c
    vendor/hal/src/stm32h7xx_hal_eth_ex.c
    ../../third_party/lwip/src/core/init.c
    ../../third_party/lwip/src/core/def.c
    ../../third_party/lwip/src/core/inet_chksum.c
    ../../third_party/lwip/src/core/ip.c
    ../../third_party/lwip/src/core/mem.c
    ../../third_party/lwip/src/core/memp.c
    ../../third_party/lwip/src/core/netif.c
    ../../third_party/lwip/src/core/pbuf.c
    ../../third_party/lwip/src/core/raw.c
    ../../third_party/lwip/src/core/stats.c
    ../../third_party/lwip/src/core/sys.c
    ../../third_party/lwip/src/core/timeouts.c
    ../../third_party/lwip/src/core/udp.c
    ../../third_party/lwip/src/core/tcp.c
    ../../third_party/lwip/src/core/tcp_in.c
    ../../third_party/lwip/src/core/tcp_out.c
    ../../third_party/lwip/src/core/dns.c
    ../../third_party/lwip/src/core/ipv4/dhcp.c
    ../../third_party/lwip/src/core/ipv4/etharp.c
    ../../third_party/lwip/src/core/ipv4/icmp.c
    ../../third_party/lwip/src/core/ipv4/ip4.c
    ../../third_party/lwip/src/core/ipv4/ip4_addr.c
    ../../third_party/lwip/src/core/ipv4/ip4_frag.c
    ../../third_party/lwip/src/netif/ethernet.c
    src/jpeg.c
    vendor/bsp/Components/wm8994/wm8994.c
    vendor/bsp/Components/wm8994/wm8994_reg.c
    ../../kernel/services/media/media.c
    src/usb.c
    vendor/usbh/Core/Src/usbh_core.c
    vendor/usbh/Core/Src/usbh_ctlreq.c
    vendor/usbh/Core/Src/usbh_ioreq.c
    vendor/usbh/Core/Src/usbh_pipes.c
    vendor/usbh/MSC/Src/usbh_msc.c
    vendor/usbh/MSC/Src/usbh_msc_bot.c
    vendor/usbh/MSC/Src/usbh_msc_scsi.c
    vendor/hal/src/stm32h7xx_hal_hcd.c
    vendor/hal/src/stm32h7xx_ll_usb.c
    ../../kernel/services/storage/fat.c
    ../../kernel/services/storage/files.c
    ../../third_party/littlefs/lfs.c
    ../../third_party/littlefs/lfs_util.c
    ../../kernel/services/manage/manage.c
    ../../kernel/services/config/config.c
    ../../kernel/services/sign/sign.c
    ../../kernel/services/sign/sha256.c
    ../../kernel/services/sign/pubkey.c
    ../../kernel/services/splash/splash.c
    ../../kernel/services/splash/logo.c
    ../../third_party/micro-ecc/uECC.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_sd.c
    vendor/hal/src/stm32h7xx_hal_sd.c
    vendor/hal/src/stm32h7xx_hal_sd_ex.c
    vendor/hal/src/stm32h7xx_ll_sdmmc.c
    vendor/hal/src/stm32h7xx_ll_delayblock.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_qspi.c
    vendor/bsp/Components/mt25tl01g/mt25tl01g.c
    vendor/hal/src/stm32h7xx_hal_qspi.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_lcd.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_ts.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_bus.c
    vendor/bsp/Components/nt35510/nt35510.c
    vendor/bsp/Components/nt35510/nt35510_reg.c
    vendor/bsp/Components/otm8009a/otm8009a.c
    vendor/bsp/Components/otm8009a/otm8009a_reg.c
    vendor/bsp/Components/adv7533/adv7533.c
    vendor/bsp/Components/adv7533/adv7533_reg.c
    vendor/bsp/Components/ft6x06/ft6x06.c
    vendor/bsp/Components/ft6x06/ft6x06_reg.c
    vendor/hal/src/stm32h7xx_hal_ltdc.c
    vendor/hal/src/stm32h7xx_hal_ltdc_ex.c
    vendor/hal/src/stm32h7xx_hal_dsi.c
    vendor/hal/src/stm32h7xx_hal_dma2d.c
    src/sensors.c
    src/io.c
    vendor/hal/src/stm32h7xx_hal_dma.c
    vendor/hal/src/stm32h7xx_hal_dma_ex.c
    vendor/hal/src/stm32h7xx_hal_adc.c
    vendor/hal/src/stm32h7xx_hal_adc_ex.c
    vendor/hal/src/stm32h7xx_hal_sai.c
    vendor/hal/src/stm32h7xx_hal_sai_ex.c
    vendor/hal/src/stm32h7xx_hal_i2c.c
    vendor/hal/src/stm32h7xx_hal_i2c_ex.c
    ../../third_party/FreeRTOS/tasks.c
    ../../third_party/FreeRTOS/list.c
    ../../third_party/FreeRTOS/portable/GCC/ARM_CM7/r0p1/port.c
    vendor/bsp/STM32H747I-DISCO/stm32h747i_discovery_sdram.c
    vendor/bsp/Components/is42s32800j/is42s32800j.c
    vendor/hal/src/stm32h7xx_hal_sdram.c
    vendor/hal/src/stm32h7xx_hal_mdma.c
    vendor/hal/src/stm32h7xx_ll_fmc.c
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
set_target_properties(embrinos PROPERTIES SUFFIX ".elf" LINK_DEPENDS ${LINKER_SCRIPT})

target_include_directories(embrinos PRIVATE
    src
    vendor/ethernet/lan8742
    ../../third_party/lwip/src/include
    ../../kernel/include
    ../../kernel
    ../../kernel/os
    ../../kernel/services/kgate
    ../../kernel/services/graphics
    ../../kernel/services/home
    ../../kernel/services/storage
    ../../kernel/services/media
    ../../third_party/littlefs
    ../../kernel/services/manage
    ../../kernel/services/sign
    ../../kernel/services/config
    ../../kernel/services/splash
    ../../third_party/micro-ecc
    ../../third_party/FreeRTOS/include
    ../../third_party/FreeRTOS/portable/GCC/ARM_CM7/r0p1
)
target_include_directories(embrinos SYSTEM PRIVATE
    vendor/cmsis/include
    vendor/cmsis/device
    vendor/hal/inc
    vendor/bsp/STM32H747I-DISCO
    vendor/bsp/Components/Common
    vendor/bsp/Components/mt25tl01g
    vendor/bsp/Components/wm8994
    vendor/usbh/Core/Inc
    vendor/usbh/MSC/Inc
    vendor/bsp/Components/is42s32800j
)
target_compile_definitions(embrinos PRIVATE STM32H747xx CORE_CM7 USE_HAL_DRIVER)

# Warnings in unmodified vendor code are not ours to fix.
get_target_property(all_sources embrinos SOURCES)
list(FILTER all_sources INCLUDE REGEX "^vendor/")
set_source_files_properties(${all_sources} PROPERTIES COMPILE_OPTIONS -w)

# Only P-256 is used, and only to verify. Its warnings are not ours to fix.
set_source_files_properties(../../third_party/micro-ecc/uECC.c PROPERTIES COMPILE_OPTIONS "-w;-O2")
target_compile_definitions(embrinos PRIVATE uECC_SUPPORTS_secp160r1=0 uECC_SUPPORTS_secp192r1=0
    uECC_SUPPORTS_secp224r1=0 uECC_SUPPORTS_secp256k1=0 uECC_SUPPORT_COMPRESSED_POINT=0)

set(CPU_FLAGS -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)
target_compile_options(embrinos PRIVATE
    ${CPU_FLAGS} -g3 -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra>
    $<$<CONFIG:Debug>:-Og>
    $<$<CONFIG:Release>:-O2>
)
target_link_options(embrinos PRIVATE
    ${CPU_FLAGS} -T${LINKER_SCRIPT} --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections -Wl,-Map=embrinos.map -Wl,--print-memory-usage -Wl,--no-warn-rwx-segments
)

# LittleFS with fixed buffers and without its own messages.
target_compile_definitions(embrinos PRIVATE LFS_NO_MALLOC LFS_NO_DEBUG LFS_NO_WARN LFS_NO_ERROR
    LFS_NO_ASSERT)

# Pictures are decoded and turned for the panel many times a second: optimise these always.
set_source_files_properties(src/jpeg.c src/display.c PROPERTIES COMPILE_OPTIONS -O2)
