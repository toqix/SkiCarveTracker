/* Algorithm A: direct gyro integration of the Euler angles.
 *
 * Theta_0 (roll/pitch) is taken from the accelerometer while standing still, yaw = 0.
 * Afterwards Theta_k = Theta_{k-1} + dt/2 * (omega_{k-1} + omega_k)  (trapezoidal rule).
 * No drift correction: the gyro bias accumulates over time.
 */
#include "logger/rtos_logf.h"
#include "orientation_processing.h"

#include <math.h>
#include <stdbool.h>

// Only take the initial orientation from the accelerometer when |a| is close to 1 g.
#define ACC_GATE_G_ERR 0.1f

static float roll = 0.0f, pitch = 0.0f, yaw = 0.0f;          // Theta [rad]
static float prev_gx = 0.0f, prev_gy = 0.0f, prev_gz = 0.0f; // omega_{k-1} [rad/s]
static bool integration_initialized = false;

void alg_a_reset(void) {
  roll = pitch = yaw = 0.0f;
  prev_gx = prev_gy = prev_gz = 0.0f;
  integration_initialized = false;
}

void alg_a_integration(const struct imu_sample *sample, float dt_s, struct orientation *orientation) {
  float ax = sample->acc_x, ay = sample->acc_y, az = sample->acc_z;
  float gx = sample->gyr_x, gy = sample->gyr_y, gz = sample->gyr_z;

  float a_norm = sqrtf(ax * ax + ay * ay + az * az); // ||acceleration|| [g]

  // Start-up: Theta_0 from the gravity vector (only while standing still start on 0 if failed).
  if (!integration_initialized) {
    if (fabsf(1.0f - a_norm) >= ACC_GATE_G_ERR) {
      LOGF_WRN("orientation: failed to get theta_0 from accell\n");
      return;
    }
    roll = atan2f(ay, az);
    pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
    yaw = 0.0f; // not observable from the accelerometer
    integration_initialized = true;
  } else if (dt_s > 0.0f) {
    // Trapezoidal quadrature of omega:
    float h = 0.5f * dt_s;
    roll += h * (prev_gx + gx);
    pitch += h * (prev_gy + gy);
    yaw += h * (prev_gz + gz);
  }

  prev_gx = gx;
  prev_gy = gy;
  prev_gz = gz;

  orientation->roll = roll;
  orientation->pitch = pitch;
  orientation->yaw = yaw;
  orientation->g = a_norm;
}
