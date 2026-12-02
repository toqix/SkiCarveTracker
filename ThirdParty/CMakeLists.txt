add_subdirectory(FreeRTOS)

# LSM6DSV16BX driver from the ETH PBL course (Philipp Schilk), copied from LAB09.
# Used by Application/imu/task_imu.c.
add_library(lsm6dsv16bx STATIC lsm6dsv16bx-pbl/src/lsm6dsv16bx.c)
target_include_directories(lsm6dsv16bx PUBLIC lsm6dsv16bx-pbl/inc)

# The ST driver (git submodule lsm6dsv16bx-pid) is not built: its type and
# function names overlap with the course driver above (both use the
# lsm6dsv16bx_ prefix).
