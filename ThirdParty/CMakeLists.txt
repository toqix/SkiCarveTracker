add_subdirectory(FreeRTOS)

# LSM6DSV16BX driver from the ETH PBL course (Philipp Schilk), copied from LAB09.
add_library(lsm6dsv16bx STATIC lsm6dsv16bx-pbl/src/lsm6dsv16bx.c)
target_include_directories(lsm6dsv16bx PUBLIC lsm6dsv16bx-pbl/inc)

# BMP280 barometric pressure sensor driver.
add_subdirectory(bmp280)

# FlashDB (git submodule, pinned to 2.2.0): time series database for the recorded runs.
# Configuration (fdb_cfg.h, fal_cfg.h) and the flash driver live in Application/storage.
add_library(flashdb STATIC
    FlashDB/src/fdb.c
    FlashDB/src/fdb_tsdb.c
    FlashDB/src/fdb_utils.c
    FlashDB/port/fal/src/fal.c
    FlashDB/port/fal/src/fal_flash.c
    FlashDB/port/fal/src/fal_partition.c
)
target_include_directories(flashdb PUBLIC
    FlashDB/inc
    FlashDB/port/fal/inc
    ${CMAKE_SOURCE_DIR}/Application/storage
)
