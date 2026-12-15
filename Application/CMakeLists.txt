# User application.
#
# Every .c file below Application/ is picked up automatically (CONFIGURE_DEPENDS
# re-runs the glob on each build, so new files need no CMake edit).
# Include headers relative to Application/, e.g. #include "sensors/imu.h".

file(GLOB_RECURSE APPLICATION_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.c
)

add_library(application OBJECT ${APPLICATION_SOURCES})

target_include_directories(application PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Config
)

target_link_libraries(application PUBLIC
    stm32cubemx
    freertos
    lsm6dsv16bx
    bmp280
    flashdb
)

# Strict warnings only for our own code (not for HAL / FreeRTOS).
target_compile_options(application PRIVATE
    -Wall -Wextra -Wpedantic -Wshadow -Wdouble-promotion -Wundef
)
