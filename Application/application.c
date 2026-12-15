/**
 * @file application.c
 * @brief Application entry point: creates the RTOS tasks and starts the scheduler.
 */

#include "application.h"

#include "control/task_control.h"
#include "main.h"

#include "barometer/task_barometer.h"
#include "drivers/rtos_i2c.h"
#include "drivers/rtos_spi.h"
#include "imu/task_imu.h"
#include "logger/rtos_logf.h"
#include "processing/task_processing.h"
#include "storage/storage.h"

#include "FreeRTOS.h"
#include "processing/task_run_detection.h"
#include "task.h"

int app_main(void) {
  // Order matters: infrastructure first, then the tasks that use it.
  if (rtos_logf_init() != 0) return 1;
  if (rtos_spi2_setup() != 0) return 1;
  if (rtos_i2c_setup() != 0) return 1;
  if (storage_init() != 0) return 1;
  if (task_imu_setup() != 0) return 1; // creates imu_queue
  if (task_barometer_setup() != 0) return 1;
  if (task_run_detection_setup() != 0) return 1;
  if (task_processing_setup() != 0) return 1; // consumes imu_queue
  if (task_control_setup() != 0) return 1;    // finally start the system state machine

  vTaskStartScheduler(); // never returns
  return 2;
}
