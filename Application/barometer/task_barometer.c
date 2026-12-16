#include "task_barometer.h"

#include <stdbool.h>
#include <stdlib.h>

#include "bmp280.h"
#include "drivers/rtos_i2c.h"
#include "logger/rtos_logf.h"

#define STACK_SIZE 1000
TaskHandle_t task_barometer = 0;              // Task handle.
StaticTask_t task_barometer_tcb = {0};        // Task tcb.
StackType_t task_barometer_stack[STACK_SIZE]; // Task stack.

#define BAROMETER_MEASURING_INTERVAL_MS 1000 // 1 Hz

#define BAROMETER_QUEUE_LEN 32
QueueHandle_t barometer_queue = 0;
static StaticQueue_t barometer_queue_buf;
static uint8_t barometer_queue_storage[BAROMETER_QUEUE_LEN * sizeof(struct barometer_sample)];

static struct bmp280_reg_config config = {
    .spi3w_en = 0,
    .filter = BMP280_REG_CONFIG_FILTER_OFF, // counts in samples, not time: would lag far behind in SLEEP
    .t_sb = BMP280_REG_CONFIG_T_SB_1000MS,  // this is not used in sleep mode with forced measurements
};

static struct bmp280_reg_ctrl_meas ctrl_meas = {
    .osrs_p = BMP280_REG_CTRL_MEAS_OSRS_X16, // averages inside the sensor, ~40 ms per measurement
    .osrs_t = BMP280_REG_CTRL_MEAS_OSRS_X2,
    .mode = BMP280_REG_CTRL_MEAS_MODE_SLEEP,
};

static bmp280_err_t read_regs(uint8_t reg_adr, uint32_t n, uint8_t *buf);
static bmp280_err_t write_reg(uint8_t reg_adr, uint8_t val);

static struct bmp280_handle h = {
    .write_reg = &write_reg,
    .read_regs = &read_regs,
};

void task_barometer_entry(void *args) {
  UNUSED(args);
  if (bmp280_init(&h, ctrl_meas, config) != E_BMP280_SUCCESS) {
    Error_Handler();
  };
  LOGF_DBG("baro: init done\r\n");

  TickType_t pxPreviousWakeTime = xTaskGetTickCount();
  while (1) {
    // pdFALSE = the deadline has already passed, i.e. the MCU was in Stop 2.
    if (xTaskDelayUntil(&pxPreviousWakeTime, pdMS_TO_TICKS(BAROMETER_MEASURING_INTERVAL_MS)) == pdFALSE) {
      pxPreviousWakeTime = xTaskGetTickCount();
    }
    struct barometer_sample s = {0};
    // force a measurement
    struct bmp280_reg_ctrl_meas ctrl = ctrl_meas;
    ctrl.mode = BMP280_REG_CTRL_MEAS_MODE_FORCED;

    if (bmp280_set_ctrl_meas(&h, ctrl) != E_BMP280_SUCCESS) {
      LOGF_WRN("baro: starting measurement failed\r\n");
      continue;
    }

    s.timestamp_ms = HAL_GetTick(); // measurement is taken now by the sensor

    vTaskDelay(pdMS_TO_TICKS(80)); // wait for the data to become available

    if (bmp280_read(&h, &s.temp_centi_c, &s.press_q24_8) != E_BMP280_SUCCESS) {
      LOGF_WRN("baro: reading measurement failed\r\n");
      continue;
    }

    /*int32_t t = s.temp_centi_c;
     LOGF_DBG("baro: t=%lu  %s%ld.%02ld C  %lu Pa\r\n", (unsigned long)s.timestamp_ms, t < 0 ? "-" : "",
               (long)(labs(t) / 100), (long)(labs(t) % 100), (unsigned long)(s.press_q24_8 >> 8));
    */

    if (xQueueSend(barometer_queue, &s, 0) != pdTRUE) {
      LOGF_DBG("baro: queue full, sample dropped\r\n");
    }
  }
}

int task_barometer_setup(void) {
  if ((barometer_queue = xQueueCreateStatic(BAROMETER_QUEUE_LEN, sizeof(struct barometer_sample),
                                            barometer_queue_storage, &barometer_queue_buf)) == NULL) {
    return -1;
  }

  if ((task_barometer = xTaskCreateStatic(task_barometer_entry, "baro_task", STACK_SIZE, 0, PRIO_BAROMETER,
                                          task_barometer_stack, &task_barometer_tcb)) == NULL) {
    return -1;
  }
  return 0;
}

#define BMP280_DEV_ADDR  0x76
#define BARO_WAIT_OPTION portMAX_DELAY

static bmp280_err_t read_regs(uint8_t reg_adr, uint32_t n, uint8_t *buf) {
  if (rtos_i2c_read(BMP280_DEV_ADDR, reg_adr, I2C_MEMADD_SIZE_8BIT, buf, n, BARO_WAIT_OPTION) != 0) {
    return E_BMP280_COM_ERROR;
  }
  return E_BMP280_SUCCESS;
}

static bmp280_err_t write_reg(uint8_t reg_adr, uint8_t val) {
  if (rtos_i2c_write(BMP280_DEV_ADDR, reg_adr, I2C_MEMADD_SIZE_8BIT, &val, 1, BARO_WAIT_OPTION) != 0) {
    return E_BMP280_COM_ERROR;
  }
  return E_BMP280_SUCCESS;
}
