# Builds a native Pod:
#   kyron_add_pod(<target> NAME <text> PLACE <0-15> ICON <png> SOURCES <files...>
#                 [STACK <bytes>] [HEAP <bytes>])
# Writes <target>.kpod. PLACE is where in external flash the Pod is stored and linked for.
set(KYRON_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(KYRON_PORT stm32h747-disco CACHE STRING "Board port the Pod is linked for")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

function(kyron_add_pod target)
    cmake_parse_arguments(POD "" "NAME;PLACE;ICON;STACK;HEAP" "SOURCES" ${ARGN})
    if(NOT POD_STACK)
        set(POD_STACK 16384)
    endif()
    if(NOT POD_HEAP)
        set(POD_HEAP 16384)
    endif()
    include(${KYRON_ROOT}/ports/${KYRON_PORT}/pod_memory.cmake)
    math(EXPR flash "${KYRON_POD_STORE} + ${POD_PLACE} * ${KYRON_POD_PLACE_SIZE}" OUTPUT_FORMAT HEXADECIMAL)
    set(memory_ld ${CMAKE_CURRENT_BINARY_DIR}/pod_memory.ld)
    file(WRITE ${memory_ld} "MEMORY
{
    CODE (rx) : ORIGIN = ${flash}, LENGTH = ${KYRON_POD_PLACE_SIZE}
    RAM  (rw) : ORIGIN = ${KYRON_POD_RAM}, LENGTH = ${KYRON_POD_RAM_SIZE}
    FRAME (rw) : ORIGIN = ${KYRON_POD_FRAME}, LENGTH = ${KYRON_POD_FRAME_SIZE}
}
")
    set(icon_c ${CMAKE_CURRENT_BINARY_DIR}/icon.c)
    add_custom_command(OUTPUT ${icon_c}
        COMMAND ${Python3_EXECUTABLE} ${KYRON_ROOT}/tools/icon2c.py
                ${CMAKE_CURRENT_SOURCE_DIR}/${POD_ICON} ${icon_c}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${POD_ICON} ${KYRON_ROOT}/tools/icon2c.py
        VERBATIM)

    set(cpu -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)
    add_executable(${target} ${POD_SOURCES} ${icon_c}
        ${KYRON_ROOT}/sdk/src/pod_start.c
        ${KYRON_ROOT}/sdk/src/kgate_arm.c
        ${KYRON_ROOT}/sdk/gfx/pg.c)
    set_target_properties(${target} PROPERTIES SUFFIX ".elf"
        LINK_DEPENDS "${memory_ld};${KYRON_ROOT}/sdk/pod.ld")
    target_include_directories(${target} PRIVATE ${KYRON_ROOT}/include ${KYRON_ROOT}/sdk/gfx)
    target_compile_definitions(${target} PRIVATE POD_NAME="${POD_NAME}")
    target_compile_options(${target} PRIVATE ${cpu} -O2 -g3 -fno-math-errno -Wall -Wextra
        -ffunction-sections -fdata-sections)
    target_link_options(${target} PRIVATE ${cpu} -nostartfiles --specs=nano.specs --specs=nosys.specs -u _printf_float
        -T${memory_ld} -T${KYRON_ROOT}/sdk/pod.ld
        -Wl,--defsym=__pod_stack_size=${POD_STACK} -Wl,--defsym=__pod_heap_size=${POD_HEAP}
        -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,--print-memory-usage)

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${target}.bin
        COMMAND ${Python3_EXECUTABLE} ${KYRON_ROOT}/tools/kpod-pack.py ${target}.bin ${target}.kpod
        VERBATIM)
endfunction()
