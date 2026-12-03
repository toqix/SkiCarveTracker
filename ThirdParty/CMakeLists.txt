add_subdirectory(FreeRTOS)

# LSM6DSV16BX driver from the ETH PBL course (Philipp Schilk), copied from LAB09.
add_library(lsm6dsv16bx STATIC lsm6dsv16bx-pbl/src/lsm6dsv16bx.c)
target_include_directories(lsm6dsv16bx PUBLIC lsm6dsv16bx-pbl/inc)

# BMP280 barometric pressure sensor driver.
add_subdirectory(bmp280)
