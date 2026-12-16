/* Algorithm A: direct gyro integration of the Euler angles.
 *
 * Theta_0 (roll/pitch) is taken from the accelerometer while standing still, yaw = 0.
 * The gyro measures omega in the boot frame, so it is first converted to the Euler angle
 * rates: Theta' = E^-1(Theta) * omega, with E evaluated at the last known orientation.
 * Afterwards Theta_k = Theta_{k-1} + dt/2 * (Theta'_{k-1} + Theta'_k)  (trapezoidal rule).
 * No drift correction: the gyro bias accumulates over time.
 */
#include "logger/rtos_logf.h"
#include "orientation_processing.h"

#include <math.h>
#include <stdbool.h>

// Only take the initial orientation from the accelerometer when |a| is close to 1 g.
#define ACC_GATE_G_ERR 0.1f

// E is singular at +-90 deg pitch (gimbal lock): keep |cos(pitch)| above this to avoid dividing by 0.
#define MIN_COS_PITCH 0.01f

static float roll = 0.0f, pitch = 0.0f, yaw = 0.0f;                   // Theta [rad]
static float prev_droll = 0.0f, prev_dpitch = 0.0f, prev_dyaw = 0.0f; // Theta'_{k-1} [rad/s]
static bool integration_initialized = false;

void alg_a_reset(void) {
  roll = pitch = yaw = 0.0f;
  prev_droll = prev_dpitch = prev_dyaw = 0.0f;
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
    dt_s = 0.0f; // nothing to integrate yet
  }

  // Boot rates -> Euler angle rates (E^-1 * omega):
  float sr = sinf(roll), cr = cosf(roll), cp = cosf(pitch);
  if (fabsf(cp) < MIN_COS_PITCH) cp = copysignf(MIN_COS_PITCH, cp);
  float dyaw = (sr * gy + cr * gz) / cp;
  float dpitch = cr * gy - sr * gz;
  float droll = gx + sinf(pitch) * dyaw;

  if (dt_s > 0.0f) {
    // Trapezoidal quadrature of the Euler angle rates:
    float h = 0.5f * dt_s;
    roll += h * (prev_droll + droll);
    pitch += h * (prev_dpitch + dpitch);
    yaw += h * (prev_dyaw + dyaw);
  }

  prev_droll = droll;
  prev_dpitch = dpitch;
  prev_dyaw = dyaw;

  orientation->roll = roll;
  orientation->pitch = pitch;
  orientation->yaw = yaw;
  orientation->g = a_norm;
}
