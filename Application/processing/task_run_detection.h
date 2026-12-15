#pragma once

#include "FreeRTOS.h"
#include "float.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

/** Handle of the run detection task. */
extern TaskHandle_t task_run_detection;

extern volatile float current_altitude;

int task_run_detection_setup(void);