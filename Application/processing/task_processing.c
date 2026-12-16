/**
 * @file task_processing.c
 * @brief Consumer of imu_queue: runs the processing pipeline during a run.
 *
 *   imu_queue -> pre-processing        (dt, IMU time -> STM32 time; this file)
 *             -> orientation processing (orientation_processing.c)
 *             -> turn processing        (turn_processing.c)
 */
#include "task_processing.h"

#include "FreeRTOS.h"
#include "control/control.h"
#include "imu/task_imu.h"
#include "logger/rtos_logf.h"
#include "main.h"
#include "portmacro.h"
#include "processing/orientation/orientation_processing.h"
#include "processing/task_run_detection.h"
#include "processing/turn_processing.h"
#include "projdefs.h"
#include "queue.h"
#include "semphr.h"
#include "storage/storage.h"
#include "task.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define STACK_SIZE 500

TaskHandle_t task_processing = 0;
StaticTask_t task_processing_tcb = {0};
StackType_t task_processing_stack[STACK_SIZE];

// ==== Output Data Buffer (do not copy this is very large) ====
struct run current_run = {0};

// ==== Pre-Processing: Sample Timing ==========================================

// dt is taken from the IMU's own timestamp
#define NOMINAL_DT_US (1000000u / IMU_ODR) // Hz ODR -> us
#define MAX_DT_US     (5u * NOMINAL_DT_US) // larger gap -> samples were lost, don't integrate across it

static uint64_t last_timestamp_ns = 0;
static bool has_last_timestamp = false;

/**
 * @brief Time since the previous sample in us, or 0 if there is no usable previous sample
 *        (first sample, timestamp wrap or gap from dropped samples).
 */
static uint32_t compute_dt_us(uint64_t timestamp_ns) {
  uint32_t dt_us = 0;

  if (has_last_timestamp && timestamp_ns > last_timestamp_ns) {
    uint64_t diff_us = (timestamp_ns - last_timestamp_ns) / 1000u;
    if (diff_us <= MAX_DT_US) {
      dt_us = (uint32_t)diff_us;
    } else {
      LOGF_WRN("processing: sample gap of %lu us\r\n", (unsigned long)diff_us);
    }
  }

  last_timestamp_ns = timestamp_ns;
  has_last_timestamp = true;
  return dt_us;
}

// ==== Pre-Processing: IMU time -> STM32 time =================================

// Anchor: one IMU timestamp and the STM32 tick it corresponds to, set at run start.
static bool has_tick_anchor = false;
static uint64_t anchor_imu_ns = 0;
static TickType_t anchor_tick = 0;

/**
 * @brief Set the anchor from the first sample of a run.
 *
 * Call directly after the sample was dequeued. The IMU task pushes a whole FIFO
 * batch at once (and runs at higher priority), so the newest sample in the queue
 * was measured roughly "now"; this sample is older by the number of samples still
 * waiting behind it.
 */
static void set_tick_anchor(uint64_t timestamp_ns) {
  UBaseType_t newer_samples = uxQueueMessagesWaiting(imu_queue);
  uint32_t age_ms = (uint32_t)((newer_samples * NOMINAL_DT_US) / 1000u);

  anchor_imu_ns = timestamp_ns;
  anchor_tick = xTaskGetTickCount() - pdMS_TO_TICKS(age_ms);
  has_tick_anchor = true;
}

/** @brief Convert an IMU timestamp to STM32 time in ms using the run's anchor. */
static uint32_t imu_ns_to_ms(uint64_t timestamp_ns) {
  uint32_t anchor_ms = (uint32_t)pdTICKS_TO_MS(anchor_tick);
  if (timestamp_ns < anchor_imu_ns) return anchor_ms; // IMU counter wrapped (~26 h), should not happen
  return anchor_ms + (uint32_t)((timestamp_ns - anchor_imu_ns) / 1000000ull);
}

// ==== Pre-Processing: Interface ==============================================

/** @brief Reset the pre-processing state (call at the start of a run). */
static void pre_processing_reset(void) {
  has_last_timestamp = false;
  has_tick_anchor = false;
}

/**
 * @brief Pre-process a freshly dequeued sample.
 *
 * Must be called directly after xQueueReceive (see set_tick_anchor()).
 *
 * @return Time since the previous sample [s], 0 if there is no valid time step.
 */
static float pre_process(const struct imu_sample *sample) {
  if (!has_tick_anchor) set_tick_anchor(sample->timestamp_ns);

  uint32_t dt_us = compute_dt_us(sample->timestamp_ns);
  return (float)dt_us * 1e-6f;
}

// ==== Entry Point ============================================================

static void task_processing_entry(void *args) {
  UNUSED(args);

  bool inRun = false;
  float alt_start = 0.0f;

  while (1) {
    // wait for the run to start
    uint32_t ev = 0;
    if (!inRun) {
      if (xTaskNotifyWait(0, CMD_BEGIN | CMD_END, &ev, portMAX_DELAY) != pdTRUE) continue;
      if (!(ev & CMD_BEGIN)) continue;
      inRun = true;

      // reset old stale entries
      xQueueReset(imu_queue);
      pre_processing_reset();
      orientation_reset();
      turn_reset();
      memset(&current_run, 0, sizeof current_run); // may hold an older run (previous run or export)
      alt_start = current_altitude;
      LOGF_INF("Starting run tracking!\n");
    }

    if (xTaskNotifyWait(0, CMD_END, &ev, 0) == pdTRUE && (ev & CMD_END)) {
      inRun = false;
      current_run.vertical_m = alt_start - current_altitude;
      LOGF_INF("Stopping run tracking!\n");
      if (current_run.len > 0) {
        storage_save_run(&current_run); // a failure is logged, the run is lost
      } else {
        LOGF_INF("processing: run without turns, not saved\r\n");
      }
      control_post(EV_SAVED); // also without saving: control waits for it in SAVING
      continue;
    }
    struct imu_sample sample;
    // Finite wait: after the IMU stopped the queue stays empty, CMD_END must still be seen.
    if (xQueueReceive(imu_queue, &sample, pdMS_TO_TICKS(100)) != pdTRUE) continue;

    // 1) Pre-processing (must directly follow xQueueReceive):
    float dt_s = pre_process(&sample);

    // 2) Orientation processing:
    struct orientation resulting_orientation = {0};
    // timing the algorithm can be done here
    orientation_process(&sample, dt_s, &resulting_orientation);
    resulting_orientation.timestamp_ms = imu_ns_to_ms(sample.timestamp_ns);

    // 3) Turn processing:
    process_turns(&resulting_orientation, &current_run);

    // TESTING: print every 12th sample (~5 Hz at 60 Hz ODR)
    static uint32_t print_cnt = 0;
    if (++print_cnt >= 12) {
      print_cnt = 0;
      print_orientation_deg(&resulting_orientation);
    }
  }
}

// ==== Setup ==================================================================

int task_processing_setup(void) {
  task_processing = xTaskCreateStatic(task_processing_entry, "processing", STACK_SIZE, 0, PRIO_PROCESSING,
                                      task_processing_stack, &task_processing_tcb);
  if (task_processing == 0) return 1;

  return 0;
}
