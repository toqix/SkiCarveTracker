/**
 * @file task_imu.h
 * @brief FreeRTOS task retrieve data from IMU.
 * @author Philipp Schilk, 2024
 */
#ifndef TASK_IMU_H_
#define TASK_IMU_H_

#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"

struct imu_sample {
  int16_t acc_x;
  int16_t acc_y;
  int16_t acc_z;
  int16_t gyr_x;
  int16_t gyr_y;
  int16_t gyr_z;
  uint64_t timestamp_ns;
};

/** Queue of `struct imu_sample`, filled by the IMU task (replaces the lab's game queues). */
extern QueueHandle_t imu_queue;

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
