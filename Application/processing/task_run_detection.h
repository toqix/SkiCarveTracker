#pragma once

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

/** Handle of the run detection task. */
extern TaskHandle_t task_run_detection;

extern SemaphoreHandle_t semph_runstarted;
extern SemaphoreHandle_t semph_runended;

int task_run_detection_setup(void);