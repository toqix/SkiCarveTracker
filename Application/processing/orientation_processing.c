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

// ==== Orientation Processing Algorithms =====
// All angles in rad. dt_s == 0 means "no valid time step": state is not integrated.

/* Algorithm 1: accelerometer only (a in g, board frame) */
static void algorithm1_simple(const struct imu_sample *sample, float dt_s, struct orientation *orientation) {
  (void)dt_s;
  float ax = sample->acc_x, ay = sample->acc_y, az = sample->acc_z;

  orientation->roll = atan2f(ay, az);
  orientation->pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
  orientation->yaw = 0.0f; // not observable from the accelerometer
  orientation->g = sqrtf(ax * ax + ay * ay + az * az);
}

/* Algorithm 2: Mahony complementary filter (Mahony et al., 2008).
 *
 * Gyro is integrated into a quaternion; the cross product between measured and
 * estimated gravity direction is the error that is fed back (PI controller) into
 * the gyro rate. Yaw has no reference and is relative to the
 * orientation at filter start.
 */
#define MAHONY_KP 0.5f // proportional gain [1/s]: how fast the accelerometer pulls the estimate
#define MAHONY_KI 0.0f // integral gain [1/s^2]: online gyro bias estimation (0 = off)

// Only trust the accelerometer as gravity reference when |a| is close to 1 g.
// While carving, centripetal acceleration dominates and would tilt the estimate.
#define ACC_GATE_G_ERR 0.1f

static float q0 = 1.0f, q1 = 0.0f, q2 = 0.0f, q3 = 0.0f; // body -> earth
static float integral_x = 0.0f, integral_y = 0.0f, integral_z = 0.0f;
static bool mahony_initialized = false;

static void mahony_reset(void) {
  q0 = 1.0f;
  q1 = q2 = q3 = 0.0f;
  integral_x = integral_y = integral_z = 0.0f;
  mahony_initialized = false;
}

/** @brief Initialise the quaternion from the accelerometer tilt (roll/pitch), yaw = 0. */
static void mahony_init_from_acc(float ax, float ay, float az) {
  float roll = atan2f(ay, az);
  float pitch = atan2f(-ax, sqrtf(ay * ay + az * az));

  float cr = cosf(roll * 0.5f), sr = sinf(roll * 0.5f);
  float cp = cosf(pitch * 0.5f), sp = sinf(pitch * 0.5f);

  // ZYX Euler -> quaternion with yaw = 0:
  q0 = cr * cp;
  q1 = sr * cp;
  q2 = cr * sp;
  q3 = -sr * sp;
}

static void algorithm2_mahony(const struct imu_sample *sample, float dt_s, struct orientation *orientation) {
  float ax = sample->acc_x, ay = sample->acc_y, az = sample->acc_z;
  float gx = sample->gyr_x, gy = sample->gyr_y, gz = sample->gyr_z;

  float a_norm = sqrtf(ax * ax + ay * ay + az * az); // ||acceleration|| [g]
  bool acc_valid = fabsf(1.0f - a_norm) < ACC_GATE_G_ERR;

  // Start-up: take roll/pitch directly from gravity once a plausible sample arrives.
  if (!mahony_initialized) {
    if (!acc_valid) return; // this means that the proccessign can only start while standing still
    mahony_init_from_acc(ax, ay, az);
    mahony_initialized = true;
    dt_s = 0.0f; // nothing to integrate yet
  }

  if (dt_s > 0.0f) {
    // --- Feedback from accelerometer ---
    if (acc_valid) {
      ax /= a_norm;
      ay /= a_norm;
      az /= a_norm;

      // Estimated gravity direction in body frame (3rd row of rotation matrix):
      float vx = 2.0f * (q1 * q3 - q0 * q2);
      float vy = 2.0f * (q0 * q1 + q2 * q3);
      float vz = q0 * q0 - q1 * q1 - q2 * q2 + q3 * q3;

      // Error = measured x estimated:
      float ex = ay * vz - az * vy;
      float ey = az * vx - ax * vz;
      float ez = ax * vy - ay * vx;

      if (MAHONY_KI > 0.0f) {
        integral_x += MAHONY_KI * ex * dt_s;
        integral_y += MAHONY_KI * ey * dt_s;
        integral_z += MAHONY_KI * ez * dt_s;
      }

      gx += MAHONY_KP * ex + integral_x;
      gy += MAHONY_KP * ey + integral_y;
      gz += MAHONY_KP * ez + integral_z;
    } else {
      // No feedback, but keep the learned bias correction:
      gx += integral_x;
      gy += integral_y;
      gz += integral_z;
    }

    // --- Integrate q_dot = 0.5 * q (x) (0, g) ---
    float h = 0.5f * dt_s;
    float qa = q0, qb = q1, qc = q2;
    q0 += (-qb * gx - qc * gy - q3 * gz) * h;
    q1 += (qa * gx + qc * gz - q3 * gy) * h;
    q2 += (qa * gy - qb * gz + q3 * gx) * h;
    q3 += (qa * gz + qb * gy - qc * gx) * h;

    float q_norm = sqrtf(q0 * q0 + q1 * q1 + q2 * q2 + q3 * q3);
    q0 /= q_norm;
    q1 /= q_norm;
    q2 /= q_norm;
    q3 /= q_norm;
  }

  // --- Quaternion -> ZYX Euler angles [rad] ---
  float sinp = 2.0f * (q0 * q2 - q3 * q1);
  if (sinp > 1.0f) sinp = 1.0f;
  if (sinp < -1.0f) sinp = -1.0f;

  orientation->roll = atan2f(2.0f * (q0 * q1 + q2 * q3), 1.0f - 2.0f * (q1 * q1 + q2 * q2));
  orientation->pitch = asinf(sinp);
  orientation->yaw = atan2f(2.0f * (q0 * q3 + q1 * q2), 1.0f - 2.0f * (q2 * q2 + q3 * q3));
  orientation->g = a_norm;
}

// USED ORIENTATION PROCESSING ALGORITHM
static void (*process_orientation)(const struct imu_sample *sample, float dt_s,
                                   struct orientation *orientation) = &algorithm2_mahony;

// ==== Public Interface =======================================================

void orientation_reset(void) { mahony_reset(); }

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
           (unsigned long)o->timestamp_ms,                             //
           r < 0 ? "-" : "", (long)(labs(r) / 10), (long)(labs(r) % 10), //
           p < 0 ? "-" : "", (long)(labs(p) / 10), (long)(labs(p) % 10), //
           y < 0 ? "-" : "", (long)(labs(y) / 10), (long)(labs(y) % 10));
}
