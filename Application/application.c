/**
 * @file application.c
 * @brief Application entry point: creates the RTOS tasks and starts the scheduler.
 */

#include "application.h"

#include "main.h"

#include "FreeRTOS.h"
#include "task.h"

int app_main(void) {

  vTaskStartScheduler(); // never returns
  return 2;
}
