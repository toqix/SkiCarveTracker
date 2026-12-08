/**
 * @file task_imu.c
 * @brief FreeRTOS task retrieve data from IMU.
 * @author Veit Auckenthaler, adopted from (Philipp Schilk, 2024)
 */
#include "task_imu.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "control/control.h"
#include "drivers/rtos_spi.h"
#include "logger/rtos_logf.h"
#include "lsm6dsv16bx.h"
#include "lsm6dsv16bx_enums.h"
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

#define IMU_ODR       60
#define IMU_GY_ODR    LSM6DSV16BX_ODR_G_60HZ
#define IMU_XL_ODR    LSM6DSV16BX_ODR_XL_60HZ
#define IMU_GY_XL_BDR LSM6DSV16BX_BDR_GY_XL_60HZ

static uint32_t imu_tick_length_ns =
    21750; // nominal tick time per datasheet, can be made more precise by looking at the +/- 0.5% stored in the sensor

// Notification bits set by the EXTI interrupts:
#define NOTIFY_INT1 (1u << 0) // FIFO above watermark
#define NOTIFY_INT2 (1u << 1) // FIFO overrun

// Fallback: if no INT1 edge arrives within this time, read the FIFO anyway.
#define INT_TIMEOUT pdMS_TO_TICKS(1000)

// Raw sample as read from the FIFO (sensor LSBs / ticks).
struct imu_raw {
  int16_t acc_x;
  int16_t acc_y;
  int16_t acc_z;
  int16_t gyr_x;
  int16_t gyr_y;
  int16_t gyr_z;
  uint32_t timestamp; // [ticks]
};

static void imu_init(void);
static void imu_conf_gy_xl(void);
static void imu_sleep(void);
static void imu_calibrate(void);
static bool imu_retrieve_sample(struct imu_raw *raw);
static void imu_preprocess(const struct imu_raw *raw, struct imu_sample *out);
static float acc_sensitivity(enum lsm6dsv16bx_fs_xl fs);
static float gyr_sensitivity(enum lsm6dsv16bx_fs_g fs);
static lsm6dsv16bx_err_t read_regs(uint8_t reg_adr, uint32_t n, uint8_t *buf);
static lsm6dsv16bx_err_t write_regs(uint8_t reg_adr, uint32_t n, const uint8_t *buf);

static struct lsm6dsv16bx_h h = {
    .write_regs = &write_regs,
    .read_regs = &read_regs,
};

// Accelerometer and gyro config, applied by imu_conf_gy_xl():
static const struct lsm6dsv16bx_xl_conf conf_xl = {
    .mode = LSM6DSV16BX_OP_MODE_XL_HIGH_PERF, // High-performance mode.
    .odr = IMU_XL_ODR,                        // Hz sample rate.
    .fs_xl = LSM6DSV16BX_FS_XL_16G,           // +/- G scale.
    .hp_slope_xl_en = false,
    .lpf2_xl_en = false,
    .hp_lpf2_xl_bw = 0,
    .offset_enable = false,
    .offset_weight = LSM6DSV16BX_USR_OFF_W_2_NEG10,
    .offset_x = 0,
    .offset_y = 0,
    .offset_z = 0,
    .batch_rate = IMU_GY_XL_BDR,
};

static const struct lsm6dsv16bx_g_conf conf_gy = {
    .mode = LSM6DSV16BX_OP_MODE_G_HIGH_PERF,
    .odr = IMU_GY_ODR,
    .fs = LSM6DSV16BX_FS_G_2000DPS,
    .lpf1_en = false,
    .lpf1_bw = LSM6DSV16BX_LPF1_G_BW_0,
    .batch_rate = IMU_GY_XL_BDR,
};

// Scale factors, derived in imu_conf_gy_xl() from the configured full-scale ranges:
static float acc_scale = 0.0f; // [g / LSB]
static float gyr_scale = 0.0f; // [rad/s / LSB]

// Gyro bias in raw LSBs, determined by imu_calibrate():
static float gyr_offset_x = 0.0f;
static float gyr_offset_y = 0.0f;
static float gyr_offset_z = 0.0f;

// Mounting rotation sensor frame -> ski frame (z = up), determined by imu_calibrate():
static float r_mount[3][3] = {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}; // default: board mounted on its side (gravity along +y)

// Calibration is rejected if the board was not at rest:
#define CALIB_SAMPLES           30
#define CALIB_MAX_GYR_OFFSET_MDPS 5000.0f // zero-rate level per datasheet is +/-2 dps
#define CALIB_MAX_ACC_ERR_G     0.1f      // |a| must be close to 1 g

// ==== Entry Point ============================================================

static void task_imu_entry(void *args) {
  UNUSED(args);

  imu_init(); // leaves the IMU powered down

  bool streaming = false;

  while (1) {
    // Streaming: wait for INT1/INT2 (or the fallback timeout). Sleeping: wait for a command only.
    uint32_t events = 0;
    TickType_t timeout = streaming ? INT_TIMEOUT : portMAX_DELAY;
    if (xTaskNotifyWait(0, NOTIFY_INT1 | NOTIFY_INT2 | CMD_BEGIN | CMD_END | CMD_CALIBRATE, &events, timeout) != pdTRUE) {
      LOGF_DBG("imu: no FIFO interrupt within timeout, polling FIFO\r\n");
    }

    if (events & CMD_END) {
      imu_sleep();
      streaming = false;
    }

    if (events & CMD_CALIBRATE) {
      imu_calibrate(); // powers the IMU up and down again
      streaming = false;
    }

    if (events & CMD_BEGIN) {
      imu_conf_gy_xl();
      // Gyro turn-on (30 ms) + filter settling, then drop the unsettled samples.
      vTaskDelay(pdMS_TO_TICKS(50));
      lsm6dsv16bx_fifo_flush(&h);
      streaming = true;
    }

    // Leftover INT1/INT2 notifications while powered down are ignored:
    if (!streaming) continue;

    // IMU RUNNING BELOW
    if (events & NOTIFY_INT2) {
      LOGF_WRN("imu: FIFO overrun\r\n");
    }

    // Read everything that is in the FIFO:
    bool new_sample_available = true;
    while (new_sample_available) {
      struct imu_raw raw;

      new_sample_available = imu_retrieve_sample(&raw);

      if (new_sample_available) {
        struct imu_sample sample;
        imu_preprocess(&raw, &sample);

        // Timeout of zero ticks, errors ignored: the IMU task keeps running
        // and producing data, even if the consumer is not keeping up.
        if (xQueueSend(imu_queue, &sample, 0) != pdTRUE) {
          LOGF_WRN("imu: queue full, sample dropped\r\n");
        }
      }
    }
  }
}

/**
 * @brief Configure and start accelerometer and gyro (called at init and on every wake-up).
 */
static void imu_conf_gy_xl(void) {
  if (lsm6dsv16bx_config_xl(&h, &conf_xl) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  if (lsm6dsv16bx_config_g(&h, &conf_gy) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // Derive scaling from the same config that was sent to the sensor:
  acc_scale = acc_sensitivity(conf_xl.fs_xl);
  gyr_scale = gyr_sensitivity(conf_gy.fs);
}

static void imu_init(void) {
  struct lsm6dsv16bx_global_conf conf_global = {
      .disable_i2c_i3c = true,                      // Disbale I2C/I3C interface.
      .spi_mode = LSM6DSV16BX_SIM_4WIRE,            // SPI serial interface mode selection.
      .sdo_pu_en = false,                           // Disable internal pull-up on SDO pin.
      .sda_pu_en = false,                           // Disable internal pull-up on SDO pin.
      .tdm_wclk_pu_disable = true,                  // Disable internal pull-up on TDM WCLK pin.
      .tdm_out_pu_enable = false,                   // Disable internal pull-up on TDM OUT pin.
      .fifo_mode = LSM6DSV16BX_FIFO_MODE_CONTINOUS, // FIFO in continous mode.
      .fifo_wtm = 30,                               // Set FIFO watermark threshold, this allows 10 samples per fifo.
      .fifo_stop_on_wtm = false,                    // Do not stop sensing chain if fifo at threshold.
      .fifo_enable_odr_change = false,              // Disable "ODR Changed" virtual sensor.
      .ts_en = true,                                // Enable timestamp counter.
      .fifo_ts_batch_rate = LSM6DSV16BX_DEC_TS_BATCH_DEC1, // Timestamp fifo batching 1 to 1.
  };

  // Init device, apply global config:
  if (lsm6dsv16bx_init(&h, &conf_global) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // Configure and start accelerometer and gyro:
  imu_conf_gy_xl();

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

  // Load imu calibration / offset from NVS
  // Placeholder

  // The system starts in IDLE: power down until the first CMD_BEGIN.
  imu_sleep();
}

/**
 * @brief Power down accelerometer and gyro
 *
 * Same config as imu_conf_gy_xl(), only with ODR = power-down, so imu_conf_gy_xl() starts both
 * sensors again.
 */
static void imu_sleep(void) {
  struct lsm6dsv16bx_g_conf gy_off = conf_gy;
  gy_off.odr = LSM6DSV16BX_ODR_G_POWER_DOWN;
  lsm6dsv16bx_config_g(&h, &gy_off);

  struct lsm6dsv16bx_xl_conf xl_off = conf_xl;
  xl_off.odr = LSM6DSV16BX_ODR_XL_POWER_DOWN;
  lsm6dsv16bx_config_xl(&h, &xl_off);

  // Empty the FIFO so INT1 is not left high
  lsm6dsv16bx_fifo_flush(&h);
}

static void imu_calibrate(void) {
  // turn on imu
  imu_conf_gy_xl();

  // wait for the person to stand still after pressing the button
  vTaskDelay(pdMS_TO_TICKS(1000));

  // Collect samples to determine gyro offset and mounting tilt:
  if (lsm6dsv16bx_fifo_flush(&h) != E_LSM6DSV16BX_SUCCESS) {
    Error_Handler();
  }

  // sample both xl and gy as the sensor might be mounted at an angle i.e. gravity does not necessarily point up needs
  // to be adjusted as well
  int32_t sum_gx = 0, sum_gy = 0, sum_gz = 0;
  int32_t sum_ax = 0, sum_ay = 0, sum_az = 0;
  size_t count = 0;

  while (count < CALIB_SAMPLES) {
    struct imu_raw raw;

    if (imu_retrieve_sample(&raw)) {
      sum_gx += raw.gyr_x;
      sum_gy += raw.gyr_y;
      sum_gz += raw.gyr_z;
      sum_ax += raw.acc_x;
      sum_ay += raw.acc_y;
      sum_az += raw.acc_z;
      count += 1;
    }
    vTaskDelay(2);
  }

  // finish turn off imu
  imu_sleep();

  // Offset (in raw LSBs) and mean acceleration (in g):
  float off_x = (float)sum_gx / CALIB_SAMPLES;
  float off_y = (float)sum_gy / CALIB_SAMPLES;
  float off_z = (float)sum_gz / CALIB_SAMPLES;
  float ax = (float)sum_ax / CALIB_SAMPLES * acc_scale;
  float ay = (float)sum_ay / CALIB_SAMPLES * acc_scale;
  float az = (float)sum_az / CALIB_SAMPLES * acc_scale;
  float a_norm = sqrtf(ax * ax + ay * ay + az * az);

  // Zero-rate level per datasheet is +/-2 dps: much larger offsets mean the board moved during calibration.
  // reject initialisation if the board moved during calibration
  const float lsb_to_mdps = gyr_scale * (180.0f / 3.14159265f) * 1000.0f;
  LOGF_DBG("imu: calibration gyro offset = %ld %ld %ld mdps, |a| = %ld mg\r\n", (long)lroundf(off_x * lsb_to_mdps),
           (long)lroundf(off_y * lsb_to_mdps), (long)lroundf(off_z * lsb_to_mdps), (long)lroundf(a_norm * 1000.0f));

  if (fabsf(off_x * lsb_to_mdps) > CALIB_MAX_GYR_OFFSET_MDPS || fabsf(off_y * lsb_to_mdps) > CALIB_MAX_GYR_OFFSET_MDPS ||
      fabsf(off_z * lsb_to_mdps) > CALIB_MAX_GYR_OFFSET_MDPS || fabsf(a_norm - 1.0f) > CALIB_MAX_ACC_ERR_G) {
    LOGF_WRN("imu: calibration rejected, board was not at rest\r\n");
    control_post(EV_CALIB_FAIL);
    return;
  }

  gyr_offset_x = off_x;
  gyr_offset_y = off_y;
  gyr_offset_z = off_z;

  // Mounting: smallest rotation that turns the measured gravity direction u onto +z (Rodrigues):
  //   R = I + [v]x + [v]x^2 / (1 + c),  v = u x z = (uy, -ux, 0),  c = u . z = uz
  // Only the tilt is observable at rest; the heading (which board axis points along the ski)
  // is kept as mounted.
  float ux = ax / a_norm, uy = ay / a_norm, uz = az / a_norm;
  if (uz < -0.999f) {
    // upside down: 180 deg about x
    r_mount[0][0] = 1.0f, r_mount[0][1] = 0.0f, r_mount[0][2] = 0.0f;
    r_mount[1][0] = 0.0f, r_mount[1][1] = -1.0f, r_mount[1][2] = 0.0f;
    r_mount[2][0] = 0.0f, r_mount[2][1] = 0.0f, r_mount[2][2] = -1.0f;
  } else {
    float k = 1.0f / (1.0f + uz);
    r_mount[0][0] = 1.0f - ux * ux * k, r_mount[0][1] = -ux * uy * k, r_mount[0][2] = -ux;
    r_mount[1][0] = -ux * uy * k, r_mount[1][1] = 1.0f - uy * uy * k, r_mount[1][2] = -uy;
    r_mount[2][0] = ux, r_mount[2][1] = uy, r_mount[2][2] = uz;
  }

  // Store to NVS
  // PLACEHOLDER

  control_post(EV_CALIB_OK);
}

// ==== Preprocessing ==========================================================

static void imu_preprocess(const struct imu_raw *raw, struct imu_sample *out) {
  // Sensor frame, physical units, gyro bias removed:
  float a[3] = {(float)raw->acc_x * acc_scale, (float)raw->acc_y * acc_scale, (float)raw->acc_z * acc_scale};
  float g[3] = {((float)raw->gyr_x - gyr_offset_x) * gyr_scale, ((float)raw->gyr_y - gyr_offset_y) * gyr_scale,
                ((float)raw->gyr_z - gyr_offset_z) * gyr_scale};

  // Rotate into the ski frame (mounting calibration):
  out->acc_x = r_mount[0][0] * a[0] + r_mount[0][1] * a[1] + r_mount[0][2] * a[2];
  out->acc_y = r_mount[1][0] * a[0] + r_mount[1][1] * a[1] + r_mount[1][2] * a[2];
  out->acc_z = r_mount[2][0] * a[0] + r_mount[2][1] * a[1] + r_mount[2][2] * a[2];
  out->gyr_x = r_mount[0][0] * g[0] + r_mount[0][1] * g[1] + r_mount[0][2] * g[2];
  out->gyr_y = r_mount[1][0] * g[0] + r_mount[1][1] * g[1] + r_mount[1][2] * g[2];
  out->gyr_z = r_mount[2][0] * g[0] + r_mount[2][1] * g[1] + r_mount[2][2] * g[2];

  out->timestamp_ns = (uint64_t)raw->timestamp * imu_tick_length_ns;
}

/** @brief Accelerometer sensitivity [g/LSB] (datasheet, table "Mechanical characteristics"). */
static float acc_sensitivity(enum lsm6dsv16bx_fs_xl fs) {
  switch (fs) {
    case LSM6DSV16BX_FS_XL_2G:
      return 0.061e-3f;
    case LSM6DSV16BX_FS_XL_4G:
      return 0.122e-3f;
    case LSM6DSV16BX_FS_XL_8G:
      return 0.244e-3f;
    case LSM6DSV16BX_FS_XL_16G:
      return 0.488e-3f;
    default:
      Error_Handler();
      return 0.0f;
  }
}

/** @brief Gyroscope sensitivity [rad/s/LSB] (datasheet mdps/LSB converted to rad/s). */
static float gyr_sensitivity(enum lsm6dsv16bx_fs_g fs) {
  const float mdps_to_rads = 1e-3f * (3.14159265f / 180.0f);
  switch (fs) {
    case LSM6DSV16BX_FS_G_125DPS:
      return 4.375f * mdps_to_rads;
    case LSM6DSV16BX_FS_G_250DPS:
      return 8.75f * mdps_to_rads;
    case LSM6DSV16BX_FS_G_500DPS:
      return 17.5f * mdps_to_rads;
    case LSM6DSV16BX_FS_G_1000DPS:
      return 35.0f * mdps_to_rads;
    case LSM6DSV16BX_FS_G_2000DPS:
      return 70.0f * mdps_to_rads;
    case LSM6DSV16BX_FS_G_4000DPS:
      return 140.0f * mdps_to_rads;
    default:
      Error_Handler();
      return 0.0f;
  }
}

// ==== FIFO Readout ===========================================================

static uint32_t current_tag_cnt = 0;
static bool readGy = false, readXl = false, readTS = false;
static struct imu_raw current_sample = {0};

static bool imu_retrieve_sample(struct imu_raw *raw) {
  // read from fifo until a full sample was read
  while (1) {
    // Check fifo status:
    struct lsm6dsv16bx_fifo_status fifo_status;
    if (lsm6dsv16bx_fifo_get_status(&h, &fifo_status) != E_LSM6DSV16BX_SUCCESS) {
      LOGF_WRN("imu: reading FIFO status failed\r\n");
      return false;
    }
    // Retrieve FIFO sample if there are samples ready:
    if (fifo_status.fifo_fill > 0) {

      struct lsm6dsv16bx_sample buf; // Sample buffer
      if (lsm6dsv16bx_fifo_read(&h, &buf) != E_LSM6DSV16BX_SUCCESS) {
        LOGF_WRN("imu: reading FIFO entry failed\r\n");
        return false; // this can be problematic if reads continue to fail and the fifo is full -> no new interrupt but
                      // still stalled
      }

      if (!readGy && !readXl && !readTS) {
        // start processing a new sample
        current_tag_cnt = buf.tag_cnt;
      }

      if (buf.tag_cnt != current_tag_cnt) {
        // skipping a missed sample and reading the next one
        LOGF_DBG("imu: incomplete sample in FIFO, skipped\r\n");
        readGy = false;
        readXl = false;
        readTS = false;
        current_tag_cnt = buf.tag_cnt;
      }

      // read individual sample parts from the imu
      if (buf.tag == LSM6DSV16BX_TAG_SENSOR_XL_NC) {
        current_sample.acc_x = buf.x;
        current_sample.acc_y = buf.y;
        current_sample.acc_z = buf.z;
        readXl = true;
      } else if (buf.tag == LSM6DSV16BX_TAG_SENSOR_GY_NC) {
        current_sample.gyr_x = buf.x;
        current_sample.gyr_y = buf.y;
        current_sample.gyr_z = buf.z;
        readGy = true;
      } else if (buf.tag == LSM6DSV16BX_TAG_SENSOR_TIMESTAMP) {
        current_sample.timestamp = buf.timestamp;
        readTS = true;
      } else {
        continue; // skip unknown entries
      }

      if (readGy && readXl && readTS) {
        // read a full imu_sample from fifo
        readGy = false;
        readXl = false;
        readTS = false;
        *raw = current_sample;
        return true;
      }

    } else {
      return false;
    }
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
