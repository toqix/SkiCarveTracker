#include "rtos_i2c.h"
#include "semphr.h"

SemaphoreHandle_t semph_i2c_done = 0;
StaticSemaphore_t semph_i2c_done_buf = {0};

SemaphoreHandle_t mutex_i2c = 0;
StaticSemaphore_t mutex_i2c_buf = {0};

// Interrupt callbacks
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c) {
  // this can later be generalized to all / multiple i2c interfaces by introducing a custom handle holding the mutex and
  // semaphore but for now not needed in this project
  if (hi2c == &hi2c1) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(semph_i2c_done, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c) {
  if (hi2c == &hi2c1) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(semph_i2c_done, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

/**
 * @brief Initial setup for RTOS-compatible SPI2 transmission.
 *
 * @return 0 if successful, non-zero otherwise
 */
int rtos_i2c_setup(void) {

  if ((semph_i2c_done = xSemaphoreCreateCountingStatic(1, 0, &semph_i2c_done_buf)) == NULL) {
    return -1;
  }

  if ((mutex_i2c = xSemaphoreCreateMutexStatic(&mutex_i2c_buf)) == NULL) {
    return -1;
  }

  return 0;
}

int rtos_i2c_write(uint16_t devAddr, uint16_t memAddr, uint16_t memAddrSize, uint8_t *data, uint16_t len,
                   TickType_t wait_option) {

  if (xSemaphoreTake(mutex_i2c, wait_option) != pdTRUE) {
    return -1;
  }

  if (HAL_I2C_Mem_Write_IT(&hi2c1, devAddr << 1, memAddr, memAddrSize, data, len) != HAL_OK) {
    goto error;
  }

  if (xSemaphoreTake(semph_i2c_done, wait_option) != pdTRUE) {
    // maybe we have to abort hal here but i cant find a function
    goto error;
  }

  xSemaphoreGive(mutex_i2c);
  return 0;

error:
  xSemaphoreGive(mutex_i2c);
  return -1;
}

int rtos_i2c_read(uint16_t devAddr, uint16_t memAddr, uint16_t memAddrSize, uint8_t *data, uint16_t len,
                  TickType_t wait_option) {
  if (xSemaphoreTake(mutex_i2c, wait_option) != pdTRUE) {
    return -1;
  }

  if (HAL_I2C_Mem_Read_IT(&hi2c1, devAddr << 1, memAddr, memAddrSize, data, len) != HAL_OK) {
    goto error;
  }

  if (xSemaphoreTake(semph_i2c_done, wait_option) != pdTRUE) {
    // maybe we have to abort hal here but i cant find a function
    goto error;
  }

  xSemaphoreGive(mutex_i2c);
  return 0;

error:
  xSemaphoreGive(mutex_i2c);
  return -1;
}
