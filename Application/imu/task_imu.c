/**
 * @file task_imu.c
 * @brief FreeRTOS task retrieve data from IMU.
 * @author Veit Auckenthaler, adopted from (Philipp Schilk, 2024)
 */
#include "task_imu.h"

#include <stdbool.h>

#include "drivers/rtos_spi.h"
#include "logger/rtos_logf.h"
#include "lsm6dsv16bx.h"
#include "main.h"

#include "FreeRTOS.h"
#include "projdefs.h"
#include "queue.h"
#include "task.h"

// ==== Static Variables/Definitions ===========================================

#define STACK_SIZE 1000
TaskHandle_t task_imu = 0;              // Task handle.
StaticTask_t task_imu_tcb = {0};        // Task tcb.
StackType_t task_imu_stack[STACK_SIZE]; // Task stack.

#define IMU_QUEUE_LEN 32
QueueHandle_t imu_queue = 0;
static StaticQueue_t imu_queue_buf;
static uint8_t imu_queue_storage[IMU_QUEUE_LEN * sizeof(struct imu_sample)];

// Notification bits set by the EXTI interrupts:
#define NOTIFY_INT1 (1u << 0) // FIFO above watermark
#define NOTIFY_INT2 (1u << 1) // FIFO overrun

// Fallback: if no INT1 edge arrives within this time, read the FIFO anyway.
#define INT_TIMEOUT pdMS_TO_TICKS(1000)

static void imu_init(void);
static void imu_retrieve_sample(bool *did_retrieve, struct imu_sample *sample);
static lsm6dsv16bx_err_t read_regs(uint8_t reg_adr, uint32_t n, uint8_t *buf);
static lsm6dsv16bx_err_t write_regs(uint8_t reg_adr, uint32_t n, const uint8_t *buf);

static struct lsm6dsv16bx_h h = {
    .write_regs = &write_regs,
    .read_regs = &read_regs,
};

static int16_t acc_offset_x = 0;
static int16_t acc_offset_y = 0;
static int16_t acc_offset_z = 0;

// ==== Entry Point ============================================================

static void task_imu_entry(void *args) {
  UNUSED(args);

  imu_init();

  while (1) {
    // Sleep until the IMU raises INT1/INT2 (or the timeout expires):
    uint32_t events = 0;
    if (xTaskNotifyWait(0, NOTIFY_INT1 | NOTIFY_INT2, &events, INT_TIMEOUT) != pdTRUE) {
      continue;
    }

    if (events & NOTIFY_INT2) {
      LOGF_WRN("imu: FIFO overrun\r\n");
    }

    // Read everything that is in the FIFO:
    bool new_sample_available = true;
    while (new_sample_available) {
      struct imu_sample sample;

      imu_retrieve_sample(&new_sample_available, &sample);

      if (new_sample_available) {
        // Timeout of zero ticks, errors ignored: the IMU task keeps running
        // and producing data, even if the consumer is not keeping up.
        xQueueSend(imu_queue, &sample, 0);
      }
    }
  }
}

static void imu_init(void) {
  struct lsm6dsv16bx_global_conf conf_global = {
      .disable_i2c_i3c = true,                              // Disbale I2C/I3C interface.
      .spi_mode = LSM6DSV16BX_SIM_4WIRE,                    // SPI serial interface mode selection.
      .sdo_pu_en = false,                                   // Disable internal pull-up on SDO pin.
      .sda_pu_en = false,                                   // Disable internal pull-up on SDO pin.
      .tdm_wclk_pu_disable = true,                          // Disable internal pull-up on TDM WCLK pin.
      .tdm_out_pu_enable = false,                           // Disable internal pull-up on TDM OUT pin.
      .fifo_mode = LSM6DSV16BX_FIFO_MODE_CONTINOUS,         // FIFO in continous mode.
      .fifo_wtm = 20,                                       // Set FIFO watermark threshold for 20 sensor readings.
      .fifo_stop_on_wtm = false,                            // Do not stop sensing chain if fifo at threshold.
      .fifo_enable_odr_change = false,                      // Disable "ODR Changed" virtual sensor.
      .ts_en = false,                                       // Disable timestamp counter.
      .fifo_ts_batch_rate = LSM6DSV16BX_DEC_TS_BATCH_FALSE, // Timestamp fifo batching, not used.
  };

  // Init device, apply global config:
  if (lsm6dsv16bx_init(&h, &conf_global) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // Configure and start accelerometer:
  struct lsm6dsv16bx_xl_conf conf_xl = {
      .mode = LSM6DSV16BX_OP_MODE_XL_HIGH_PERF, // High-performance mode.
      .odr = LSM6DSV16BX_ODR_XL_60HZ,           // Hz sample rate.
      .fs_xl = LSM6DSV16BX_FS_XL_16G,           // +/- G scale.
      .hp_slope_xl_en = false,
      .lpf2_xl_en = false,
      .hp_lpf2_xl_bw = 0,
      .offset_enable = false,
      .offset_weight = LSM6DSV16BX_USR_OFF_W_2_NEG10,
      .offset_x = 0,
      .offset_y = 0,
      .offset_z = 0,
      .batch_rate = LSM6DSV16BX_BDR_GY_XL_30HZ,
  };

  if (lsm6dsv16bx_config_xl(&h, &conf_xl) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // Interrupts: FIFO watermark -> INT1, FIFO overrun -> INT2.
  // Push-pull, active high -> rising edge EXTI on the MCU (see CubeMX).
  struct lsm6dsv16bx_interrupt_conf conf_int = {
      .drdy_pulse = LSM6DSV16BX_DRDY_PULSED_LATCHED,
      .int_pin_drive = LSM6DSV16BX_PP_OD_PUSH_PULL,
      .int_pin_active_level = LSM6DSV16BX_H_LACTIVE_HIGH,
      .int1_en_fifo_th = true,
      .int2_en_fifo_ovr = true,
  };

  if (lsm6dsv16bx_config_interrupt(&h, &conf_int) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // Collect 15 samples to determine offset:
  vTaskDelay(200);
  if (lsm6dsv16bx_fifo_flush(&h) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  int32_t sum_x = 0;
  int32_t sum_y = 0;
  int32_t sum_z = 0;
  size_t count = 0;

  while (count < 15) {
    bool did_retrieve;
    struct imu_sample sample;
    imu_retrieve_sample(&did_retrieve, &sample);
    if (did_retrieve) {
      sum_x += sample.acc_x;
      sum_y += sample.acc_y;
      sum_z += sample.acc_z;
      count += 1;
    }
    vTaskDelay(2);
  }

  // Calculate and store offset:
  acc_offset_x = sum_x / 15;
  acc_offset_y = sum_y / 15;
  acc_offset_z = sum_z / 15;
}

static void imu_retrieve_sample(bool *did_retrieve, struct imu_sample *sample) {
  // Check fifo status:
  struct lsm6dsv16bx_fifo_status fifo_status;
  if (lsm6dsv16bx_fifo_get_status(&h, &fifo_status) != E_LSM6DSV16BX_SUCCESS) {
    *did_retrieve = false;
    return;
  }

  // Retrieve FIFO sample if there are samples ready:
  if (fifo_status.fifo_fill > 0) {

    struct lsm6dsv16bx_sample buf; // Sample buffer
    if (lsm6dsv16bx_fifo_read(&h, &buf) != E_LSM6DSV16BX_SUCCESS) {
      *did_retrieve = false;
      return;
    }

    if (buf.tag != LSM6DSV16BX_TAG_SENSOR_XL_NC) {
      *did_retrieve = false;
      return;
    }

    sample->acc_x = buf.x - acc_offset_x;
    sample->acc_y = buf.y - acc_offset_y;
    sample->acc_z = buf.z - acc_offset_z;

    *did_retrieve = true;
  } else {
    *did_retrieve = false;
    return;
  }
}

// ==== Interrupts =============================================================

// Called from HAL_GPIO_EXTI_Callback() (irq_callbacks.c):
void task_imu_int1_from_isr(void) {
  if (task_imu == 0) return;
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xTaskNotifyFromISR(task_imu, NOTIFY_INT1, eSetBits, &xHigherPriorityTaskWoken);
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

void task_imu_int2_from_isr(void) {
  if (task_imu == 0) return;
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xTaskNotifyFromISR(task_imu, NOTIFY_INT2, eSetBits, &xHigherPriorityTaskWoken);
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

// ==== Driver Interface =======================================================

static lsm6dsv16bx_err_t read_regs(uint8_t reg_adr, uint32_t n, uint8_t *buf) {
  reg_adr |= 0x80;
  if (rtos_spi2_transmit_receive(IMU_CS_GPIO_Port, IMU_CS_Pin, &reg_adr, 1, buf, n, 10) != 0) {
    return E_LSM6DSV16BX_COM_ERR;
  }
  return E_LSM6DSV16BX_SUCCESS;
}

static lsm6dsv16bx_err_t write_regs(uint8_t reg_adr, uint32_t n, const uint8_t *buf) {
  for (uint8_t i = 0; i < n; i++) {
    uint8_t tx[2] = {(reg_adr + i), buf[i]};
    if (rtos_spi2_transmit(IMU_CS_GPIO_Port, IMU_CS_Pin, tx, 2, 10) != 0) {
      return E_LSM6DSV16BX_COM_ERR;
    }
  }
  return E_LSM6DSV16BX_SUCCESS;
}

// ==== Setup ==================================================================

/**
 * @brief Initial setup for imu task.
 *
 * @return 0 if successful, non-zero otherwise
 */
int task_imu_setup(void) {
  imu_queue = xQueueCreateStatic(IMU_QUEUE_LEN, sizeof(struct imu_sample), imu_queue_storage, &imu_queue_buf);
  if (imu_queue == 0) return 1;

  task_imu = xTaskCreateStatic(task_imu_entry, // Function that implements the task.
                               "imu",          // Text name for the task.
                               STACK_SIZE,     // Number of indexes in the stack array.
                               0,              // Parameter passed into the task.
                               5,              // Priority at which the task is created.
                               task_imu_stack, // Array to use as the task's stack.
                               &task_imu_tcb); // Variable to hold the task's TCB.

  // Check for error:
  if (task_imu == 0) return 1;

  return 0;
}
