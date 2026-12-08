/**
 * @file task_processing.h
 * @brief Consumer of imu_queue: runs the processing pipeline
 *        (pre-processing -> orientation processing -> turn processing) during a run.
 */
#pragma once

#include "FreeRTOS.h"
#include "task.h"

/** Handle of the processing task. */
extern TaskHandle_t task_processing;

/**
 * @brief Creates the processing task. Call before the scheduler starts,
 *        after task_imu_setup() (needs imu_queue).
 *
 * @return 0 if successful, non-zero otherwise
 */
int task_processing_setup(void);
