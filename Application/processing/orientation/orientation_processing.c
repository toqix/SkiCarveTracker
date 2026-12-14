/**
 * @file orientation_processing.c
 * @brief Orientation estimation from IMU samples.
 *
 * roll/pitch: gyro integration, slowly pulled towards the tilt measured by the
 *             accelerometer (gravity direction).
 * yaw:        pure gyro integration (no absolute reference -> drifts slowly).
 */
#include "orientation_processing.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "logger/rtos_logf.h"

// USED ORIENTATION PROCESSING ALGORITHM
static void (*process_orientation)(const struct imu_sample *sample, float dt_s,
                                   struct orientation *orientation) = &alg_b_mahony;

// ==== Public Interface =======================================================

void orientation_reset(void) {
  alg_a_reset();
  alg_b_reset();
}

void orientation_process(const struct imu_sample *sample, float dt_s, struct orientation *orientation) {
  process_orientation(sample, dt_s, orientation);
}

// ==== Debug Output ===========================================================

#define RAD_TO_DECIDEG (1800.0f / 3.14159265f) // rad -> tenths of a degree

void print_orientation_deg(const struct orientation *o) {
  int32_t r = (int32_t)lroundf(o->roll * RAD_TO_DECIDEG);
  int32_t p = (int32_t)lroundf(o->pitch * RAD_TO_DECIDEG);
  int32_t y = (int32_t)lroundf(o->yaw * RAD_TO_DECIDEG);

  LOGF_INF("t=%lu  r/p/y = %s%ld.%ld %s%ld.%ld %s%ld.%ld deg\r\n",       //
           (unsigned long)o->timestamp_ms,                               //
           r < 0 ? "-" : "", (long)(labs(r) / 10), (long)(labs(r) % 10), //
           p < 0 ? "-" : "", (long)(labs(p) / 10), (long)(labs(p) % 10), //
           y < 0 ? "-" : "", (long)(labs(y) / 10), (long)(labs(y) % 10));
}
