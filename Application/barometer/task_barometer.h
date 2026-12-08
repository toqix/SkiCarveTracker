/**
 * @file task_barometer.h
 * @brief FreeRTOS task retrieve data from Barometer.
 * @author Veit Auckenthaler, 2026
 */
#pragma once

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <stdint.h>

struct barometer_sample {
  int32_t temp_centi_c;
  uint32_t press_q24_8;
  uint32_t timestamp_ms;
};

/** Handle of the barometer task. */
extern TaskHandle_t task_barometer;

/** Queue of `struct barometer_sample`, filled by the Barometer task. */
extern QueueHandle_t barometer_queue;

/**
 * @brief Initial setup for barometer task.
 *
 * @return 0 if successful, non-zero otherwise
 */
int task_barometer_setup(void);