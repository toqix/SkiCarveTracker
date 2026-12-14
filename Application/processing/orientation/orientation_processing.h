/**
 * @file orientation_processing.h
 * @brief Orientation estimation from IMU samples (accelerometer-only or Mahony filter).
 */
#pragma once

#include <stdint.h>

#include "imu/task_imu.h"

struct orientation { // ZYX Euler angles [rad]
  float yaw;
  float pitch;
  float roll;
  float g;
  uint32_t timestamp_ms; // time of the underlying IMU sample [ms]
};

void alg_a_reset(void);
void alg_a_integration(const struct imu_sample *sample, float dt_s, struct orientation *orientation);

void alg_b_reset(void);
void alg_b_mahony(const struct imu_sample *sample, float dt_s, struct orientation *orientation);

/** @brief Reset the filter state (call at the start of a run). */
void orientation_reset(void);

/**
 * @brief Run the selected orientation algorithm on one sample.
 *
 * @param dt_s Time since the previous sample [s]; 0 means "no valid time step":
 *             the state is not integrated.
 */
void orientation_process(const struct imu_sample *sample, float dt_s, struct orientation *orientation);

/** @brief Log an orientation in degrees with one decimal (no float printf needed). */
void print_orientation_deg(const struct orientation *o);
