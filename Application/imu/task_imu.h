/**
 * @file task_imu.h
 * @brief FreeRTOS task retrieve data from IMU.
 * @author Veit Auckenthaler, adopted from (Philipp Schilk, 2024)
 */
#ifndef TASK_IMU_H_
#define TASK_IMU_H_

#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/**
 * IMU sample in physical units, independent of the sensor's full-scale settings.
 * Gyro bias is already removed.
 */
struct imu_sample {
  float acc_x;           // [g]
  float acc_y;           // [g]
  float acc_z;           // [g]
  float gyr_x;           // [rad/s]
  float gyr_y;           // [rad/s]
  float gyr_z;           // [rad/s]
  uint64_t timestamp_ns; // [ns], IMU-internal timebase
};

/** Handle of the IMU task. */
extern TaskHandle_t task_imu;

/** Queue of `struct imu_sample`, filled by the IMU task (replaces the lab's game queues). */
extern QueueHandle_t imu_queue;

#define IMU_ODR       240
#define IMU_GY_ODR    LSM6DSV16BX_ODR_G_240HZ
#define IMU_XL_ODR    LSM6DSV16BX_ODR_XL_240HZ
#define IMU_GY_XL_BDR LSM6DSV16BX_BDR_GY_XL_240HZ

/**
 * @brief Initial setup for imu task.
 *
 * @return 0 if successful, non-zero otherwise
 */
int task_imu_setup(void);

/** @brief Call from the EXTI callback when IMU INT1 (FIFO watermark) fires. */
void task_imu_int1_from_isr(void);

/** @brief Call from the EXTI callback when IMU INT2 (FIFO overrun) fires. */
void task_imu_int2_from_isr(void);

#endif /* TASK_IMU_H_ */
