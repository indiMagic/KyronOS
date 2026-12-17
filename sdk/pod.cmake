# Builds a native Pod: kyron_add_pod(<target> <display name> <sources...>)
# Writes <target>.elf and <target>.kpod. KYRON_PORT selects the board's memory layout.
set(KYRON_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(KYRON_PORT stm32h747-disco CACHE STRING "Board port the Pod is linked for")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

function(kyron_add_pod target name)
    set(memory_ld ${KYRON_ROOT}/ports/${KYRON_PORT}/linker/pod_memory.ld)
    set(cpu -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)

    add_executable(${target} ${ARGN}
        ${KYRON_ROOT}/sdk/src/pod_start.c
        ${KYRON_ROOT}/sdk/src/kgate_arm.c)
    set_target_properties(${target} PROPERTIES SUFFIX ".elf"
        LINK_DEPENDS "${memory_ld};${KYRON_ROOT}/sdk/pod.ld")
    target_include_directories(${target} PRIVATE ${KYRON_ROOT}/include)
    target_compile_definitions(${target} PRIVATE POD_NAME="${name}")
    target_compile_options(${target} PRIVATE ${cpu} -Os -g3 -Wall -Wextra
        -ffunction-sections -fdata-sections)
    target_link_options(${target} PRIVATE ${cpu} -nostartfiles --specs=nano.specs
        -T${memory_ld} -T${KYRON_ROOT}/sdk/pod.ld
        -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,--print-memory-usage)

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${target}.bin
        COMMAND ${Python3_EXECUTABLE} ${KYRON_ROOT}/tools/kpod-pack.py ${target}.bin ${target}.kpod
        VERBATIM)
endfunction()
