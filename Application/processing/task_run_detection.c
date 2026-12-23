#include "processing/task_run_detection.h"

#include <math.h>
#include <stdint.h>

#include "barometer/task_barometer.h"
#include "control/control.h"
#include "logger/rtos_logf.h"
#include "projdefs.h"

// RUN DETECION
#define STACK_SIZE 1024

TaskHandle_t task_run_detection = 0;
StaticTask_t task_run_detection_tcb = {0};
StackType_t task_run_detection_stack[STACK_SIZE];

#define SEA_LEVEL_PRESSURE_PA 101325.0f // standard atmosphere

/**
 * @brief Pressure (Q24.8 [Pa]) to altitude [m], international barometric formula.
 *
 * The absolute value is off by the current weather (~8 m per hPa), height differences barely.
 */
static inline float q24_8_to_alt(uint32_t q24_8) {
  float pressure_pa = (float)q24_8 / 256.0f;
  return 44330.0f * (1.0f - powf(pressure_pa / SEA_LEVEL_PRESSURE_PA, 0.1903f));
}

volatile float current_altitude = 0.0f; // public most recent (racy) altitude measurement

enum motion {
  FLAT,
  DOWNHILL,
  LIFT
};

#define BUFFER_LEN          8
#define COMPARE_INTERVAL_MS 3500u // a bit below 4 s, so that the sample from 4 s ago always counts

#define RUN_END_FLAT_MS 30000u // a run ends after standing / gliding on the flat for this long

static void task_rundetection_entry(void *args) {
  UNUSED(args);

  // Ring buffer of the last samples, used to find one that is old enough to compare to
  float buffer_alt[BUFFER_LEN] = {0};
  uint32_t buffer_ms[BUFFER_LEN] = {0}; // 0 = entry not used yet
  int buffer_i = 0;                     // next entry to write

  enum motion motion = FLAT;
  uint32_t last_descent_ms = 0; // last time we were going down during a run

  while (1) {
    struct barometer_sample sample;
    if (xQueueReceive(barometer_queue, &sample, portMAX_DELAY) != pdTRUE) continue;

    current_altitude = q24_8_to_alt(sample.press_q24_8);

    // Go back from the newest entry to the first one that is old enough:
    int old = -1;
    for (int n = 1; n <= BUFFER_LEN && old < 0; n++) {
      int i = (buffer_i - n + BUFFER_LEN) % BUFFER_LEN;
      if (buffer_ms[i] != 0 && sample.timestamp_ms - buffer_ms[i] >= COMPARE_INTERVAL_MS) old = i;
    }

    // vertical speed in m/s, positive = up
    float v_ms = 0.0f;
    if (old >= 0) v_ms = 1000.0f * (current_altitude - buffer_alt[old]) / (float)(sample.timestamp_ms - buffer_ms[old]);

    buffer_alt[buffer_i] = current_altitude;
    buffer_ms[buffer_i] = sample.timestamp_ms;
    buffer_i = (buffer_i + 1) % BUFFER_LEN;

    if (old < 0) continue; // only right after start: nothing to compare to yet

    switch (motion) {
      case FLAT:
        if (v_ms > 0.5f) {
          motion = LIFT;
          control_post(EV_LIFT);
        } else if (v_ms < -0.8f) {
          motion = DOWNHILL;
          last_descent_ms = sample.timestamp_ms;
          control_post(EV_RUN_START);
        }
        break;
      case LIFT:
        if (v_ms < 0.2f) {
          motion = FLAT;
          control_post(EV_LIFT_TOP);
        }
        break;
      case DOWNHILL:
        if (v_ms < -0.3f) last_descent_ms = sample.timestamp_ms;

        // Going up ends the run at once (the next sample then detects the lift), a break only after 30 s:
        if (v_ms > 0.5f || sample.timestamp_ms - last_descent_ms >= RUN_END_FLAT_MS) {
          motion = FLAT;
          control_post(EV_RUN_END);
        }
        break;
    }
  }
}

// ==== Setup ==================================================================

int task_run_detection_setup(void) {
  // RUN DETECTION

  if ((task_run_detection = xTaskCreateStatic(task_rundetection_entry, "run detection", STACK_SIZE, 0,
                                              PRIO_RUN_DETECTION, task_run_detection_stack, &task_run_detection_tcb)) ==
      NULL) {
    return 1;
  }

  return 0;
}
