/**
 * @file turn_processing.h
 * @brief Turn detection and run statistics from the orientation stream.
 */
#pragma once

#include "orientation/orientation_processing.h"
#include <stdint.h>

enum turn_side {
  LEFT_TURN,
  RIGHT_TURN,
  NO_SIDE
};

#define TURN_SAMPLES 16
struct turn {
  float edge_deg[TURN_SAMPLES], g[TURN_SAMPLES];
  float heading_deg[TURN_SAMPLES]; // relative to the apex (fall line), +-180
  float slope_deg, duration_s;
  int number; // which turn in the whole run
  uint8_t apex_pos;
  enum turn_side side;
};

#define MAX_TURNS 128

struct run {
  uint32_t number; // assigned by storage when the run is saved, identifies the run across exports
  float vertical_m;
  int duration_s;
  int len;
  struct turn turns[MAX_TURNS];
};

void turn_reset();

extern struct run current_run; // defined in task_processing.c

/** @brief Feed one orientation into the turn detection. */
void process_turns(struct orientation *orientation, struct run *run);
