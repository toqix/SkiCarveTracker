# FreeRTOS kernel (V11.1) for Cortex-M4F / GCC.
#
# Built as an OBJECT library on purpose: port.c defines SVC_Handler /
# PendSV_Handler (via FreeRTOSConfig.h). Nothing references them by name, so a
# STATIC library would let the linker drop them and the weak defaults from the
# startup file would be used instead.
#
# FreeRTOSConfig.h lives in Application/Config (it is project configuration).

add_library(freertos OBJECT
    croutine.c
    event_groups.c
    list.c
    queue.c
    stream_buffer.c
    tasks.c
    timers.c
    portable/GCC/ARM_CM4F/port.c
)

target_include_directories(freertos PUBLIC
    include
    portable/GCC/ARM_CM4F
    ${CMAKE_SOURCE_DIR}/Application/Config
)

# FreeRTOSConfig.h includes main.h -> needs the HAL / CMSIS include paths.
target_link_libraries(freertos PUBLIC stm32cubemx)
