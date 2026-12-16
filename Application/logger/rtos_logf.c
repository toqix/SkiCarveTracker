/**
 * @file rtos_logf.c
 * @brief RTOS Logging Infrastructure.
 * @author Veit Auckenthaler adapted from Philipp Schilk, 2024
 */
#include "rtos_logf.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main.h"

#include "FreeRTOS.h"
#include "portmacro.h"
#include "projdefs.h"
#include "semphr.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_def.h"
#include "stm32l4xx_hal_uart.h"
#include "task.h"

// ==== Settings/Definitions ===================================================

// Log level filter.
// Only messages with log level equal or higher than this value will
// be logged.
#define LOG_LEVEL LOG_LEVEL_DBG

// Amount of time a task should wait to acquire a log mutex:
#define LOG_MUTEX_WAIT_OPTION portMAX_DELAY

// Amount of time a task should wait to submit a chunk to the logging queue:
#define LOG_QUEUE_WAIT_OPTION portMAX_DELAY

// Length of the logging queue (in chunks/messages):
#define LOG_QUEUE_LEN_MSG 10

// Maximum length of a chunk in the logging queue:
#define LOG_CHUNK_MSG_LEN 10

// A logging chunk:
struct log_chunk {
  char msg[LOG_CHUNK_MSG_LEN];
  size_t len;
};

// ==== Shared Resources =======================================================

#define STACK_SIZE 500

// Logging mutex.
// Must be held while submitting chunks to the logging queue.
SemaphoreHandle_t mutex_log = 0;       // Mutex handle.
StaticSemaphore_t mutex_log_buf = {0}; // Mutex buffer.

// UART 2 complete semaphore.
// Indicates that UART 2 has completed a transmission.
SemaphoreHandle_t semph_uart2_tx_done = 0;       // Semaphore handle.
StaticSemaphore_t semph_uart2_tx_done_buf = {0}; // Semaphore buffer.

// Logging Queue.
QueueHandle_t queue_log = 0;
StaticQueue_t queue_buf_log = {0};
uint8_t queue_storage_log[LOG_QUEUE_LEN_MSG * sizeof(struct log_chunk)];

// Logging overflow semaphore.
SemaphoreHandle_t semph_overflow = 0;
StaticSemaphore_t semph_overflow_buf = {0};

// ==== Public Function ========================================================

/**
 * @brief Logging function.
 *
 * @param level logging level. Must be LOG_LEVEL_x where x is DBG,INF,WRN, or ERR.
 * @param fmt printf-style format string, followed by variables to insert.
 * @return 0 on success, non-zero otherwise.
 */
int rtos_logf(unsigned int level, char *fmt, ...) {

  if (level < LOG_LEVEL) {
    return 0;
  }

  if (xSemaphoreTake(mutex_log, LOG_MUTEX_WAIT_OPTION) != pdTRUE) {
    xSemaphoreGive(semph_overflow);
    return -1;
  }

  const char *loglvl;
  switch (level) {
    case LOG_LEVEL_DBG:
      loglvl = "DBG";
      break;
    case LOG_LEVEL_INF:
      loglvl = "INF";
      break;
    case LOG_LEVEL_WRN:
      loglvl = "WRN";
      break;
    case LOG_LEVEL_ERR:
      loglvl = "ERR";
      break;
    default:
      loglvl = "---";
      break;
  }
  printf("[%012lu] <%s> \"%s\": ", HAL_GetTick(), loglvl, pcTaskGetTaskName(0));

  va_list args;
  va_start(args, fmt);
  vprintf(fmt, args);
  va_end(args);
  // Flush stdout:
  fflush(stdout);

  if (xSemaphoreGive(mutex_log) != pdTRUE) {
    return -1;
  }
  return 0;
}

// ==== Write Callback =========================================================

int _write(int file, char *ptr, int len) {
  (void)file;

  // Number of characters that still need to be sent:
  int len_left = len;

  // Keep pushing chunks to the queue until all the data has been
  // has been sent:
  while (len_left > 0) {
    struct log_chunk chunk = {0};

    int bytes_to_send = len_left < LOG_CHUNK_MSG_LEN ? len_left : LOG_CHUNK_MSG_LEN;
    chunk.len = bytes_to_send;

    memcpy(chunk.msg, ptr, bytes_to_send);

    if (xQueueSend(queue_log, &chunk, LOG_QUEUE_WAIT_OPTION) != pdPASS) {
      xSemaphoreGive(semph_overflow);
      return -1;
    }

    // Advance ptr and reduce count of characters left to send:
    ptr += chunk.len;
    len_left -= chunk.len;
  }

  return len;
}

// ==== UART Callback ==========================================================

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart) {
  if (huart == &huart2) {
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(semph_uart2_tx_done, &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
  }
}

// ==== Logging Task =========================================================

TaskHandle_t task_log = 0;              // Task handle.
StaticTask_t task_log_tcb = {0};        // Task control block.
StackType_t task_log_stack[STACK_SIZE]; // Task stack.

void task_log_entry(void *args) {
  UNUSED(args);

  while (1) {
    struct log_chunk chunk;

    if (xQueueReceive(queue_log, &chunk, portMAX_DELAY) != pdTRUE) {
      continue;
    }

    if (HAL_UART_Transmit_IT(&huart2, (uint8_t *)chunk.msg, chunk.len) != HAL_OK) {
      continue;
    }

    if (xSemaphoreTake(semph_uart2_tx_done, portMAX_DELAY) != pdTRUE) {
      HAL_UART_AbortTransmit_IT(&huart2);
      continue;
    }

    if (xSemaphoreTake(semph_overflow, 0) == pdTRUE) {
      if (HAL_UART_Transmit_IT(&huart2, (uint8_t *)"[ERROR] LOGGER OVERFLOW", 23) != HAL_OK) {
        continue;
      }

      if (xSemaphoreTake(semph_uart2_tx_done, portMAX_DELAY) != pdTRUE) {
        HAL_UART_AbortTransmit_IT(&huart2);
        continue;
      }
    }
  }
}

/**
 * @brief Initialize the logging system.
 *
 * @return 0 on success, non-zero otherwise.
 */
int rtos_logf_init(void) {

  // === Logging Task ===
  task_log = xTaskCreateStatic(task_log_entry, // Function that implements the task.
                               "log",          // Text name for the task.
                               STACK_SIZE,     // Number of indexes in the stack array.
                               0,              // Parameter passed into the task.
                               PRIO_LOG,       // Priority at which the task is created.
                               task_log_stack, // Array to use as the task's stack.
                               &task_log_tcb); // Variable to hold the task's TCB.

  if (task_log == 0) return 1; // Check for error.

  // === Logging Mutex ===
  mutex_log = xSemaphoreCreateMutexStatic(&mutex_log_buf);
  if (mutex_log == 0) return 1;
  vQueueAddToRegistry(mutex_log, "mutex_log"); // name shown in debugger

  // === UART2 done semaphore ===
  semph_uart2_tx_done =
      xSemaphoreCreateCountingStatic(1,                         // Maximum count.
                                     0,                         // Initial count.
                                     &semph_uart2_tx_done_buf); // Variable to hold semaphore's buffer.

  if (semph_uart2_tx_done == 0) return 1; // Check for error
  vQueueAddToRegistry(semph_uart2_tx_done, "semph_uart2_tx_done"); // name shown in debugger

  // === Logging Overflow Semaphore ===

  if ((semph_overflow = xSemaphoreCreateCountingStatic(32, 0, &semph_overflow_buf)) == NULL) {
    Error_Handler();
  }

  if ((queue_log = xQueueCreateStatic(LOG_QUEUE_LEN_MSG, sizeof(struct log_chunk), queue_storage_log,
                                      &queue_buf_log)) == NULL) {
    Error_Handler();
  }

  return 0;
}
