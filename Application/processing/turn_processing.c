/**
 * @file turn_processing.c
 * @brief Turn detection and run statistics from the orientation stream.
 */
#include "turn_processing.h"
#include "math.h"
#include "processing/orientation/orientation_processing.h"
#include <stdbool.h>
#include <stdint.h>

// === Ski data gathering algorithm ==
// These settings are very specific to what type of turn we want to measure in this project we focus on long carving
// turns well over a few seconds on one side of the edge.
// Additionaly here we assume very clean left right left right long carving turns with no noise or double left turn
// things
#define TURN_TIME_THRESHOLD_S   1.0f
#define TURN_ROLL_THRESHOLD_DEG 10

#define RAD2DEG 180.0f / (float)M_PI

struct trace {
  float roll, pitch, g, heading;
};

#define BUF_LEN 256
static struct trace buf[BUF_LEN];
static int buf_i = 0;
static float apex_pitch = 0.0f;
static int apex_i = 0;
static enum turn_side side = NO_SIDE;
static uint32_t start_time_ms = 0, stop_time_ms = 0;

static void start_turn(enum turn_side s, uint32_t tms) {
  side = s;
  buf_i = 0;
  apex_pitch = 0.0f;
  apex_i = 0;
  start_time_ms = tms;
}

static void sample_in_turn(float pitch, float roll, float g, float heading) {
  if (buf_i == BUF_LEN) {
    // buffer is full compact resolution to have the frequency s.t. the index of apex is kept
    int odd = apex_i % 2; // keep the apex
    for (int i = 0; i < BUF_LEN / 2; i++) {
      buf[i] = buf[2 * i + odd];
    }
    buf_i = BUF_LEN / 2;
    apex_i /= 2;
  }
  bool steeper = fabsf(apex_pitch) < fabsf(pitch);

  if (steeper) {
    apex_pitch = pitch;
    apex_i = buf_i;
  }

  buf[buf_i++] = (struct trace){.roll = roll, .pitch = pitch, .g = g, .heading = heading};
}

static void finish_turn(struct run *run, uint32_t tms) {
  stop_time_ms = tms;
  if (side == NO_SIDE || buf_i == 0 || run->len >= MAX_TURNS) return;

  struct turn turn = {
      .duration_s = (float)(stop_time_ms - start_time_ms) / 1000.0f,
      .slope_deg = fabsf(apex_pitch), // at the apex the ski points down the fall line
      .number = run->len,
      .side = side,
  };
  if (turn.duration_s < TURN_TIME_THRESHOLD_S) return;

  // spread 16 samples evenly over the turn, snapping the closest one onto the apex
  int last = buf_i - 1;
  int apex_k = last > 0 ? (apex_i * (TURN_SAMPLES - 1) + last / 2) / last : 0;
  turn.apex_pos = (uint8_t)apex_k;

  for (int k = 0; k < TURN_SAMPLES; k++) {
    int i = (k == apex_k) ? apex_i : k * last / (TURN_SAMPLES - 1);
    turn.edge_deg[k] = fabsf(buf[i].roll);
    turn.g[k] = buf[i].g;
    float h = buf[i].heading - buf[apex_i].heading; // 0 = pointing down the fall line
    turn.heading_deg[k] = h > 180.0f ? h - 360.0f : h < -180.0f ? h + 360.0f : h;
  }

  run->turns[run->len++] = turn;
}

void turn_reset() { start_turn(NO_SIDE, 0); }

#define SAMPLE_INTERVAL 10 // with 60hz orientation sample rate this results in 6 turn smaples a second

static int cnt = 0;
static float pitch = 0, roll = 0, g = 0;
void process_turns(struct orientation *orientation, struct run *run) { /* called at 60HZ */
  pitch += orientation->pitch;
  roll += orientation->roll;
  g += orientation->g;

  if (++cnt == SAMPLE_INTERVAL) {
    // only process smoothed values as deg
    cnt = 0;
    pitch = (pitch / SAMPLE_INTERVAL) * RAD2DEG;
    roll = (roll / SAMPLE_INTERVAL) * RAD2DEG;
    g /= SAMPLE_INTERVAL;
    float heading = orientation->yaw * RAD2DEG; // not averaged use most latest as sample

    enum turn_side new_side = roll > TURN_ROLL_THRESHOLD_DEG    ? LEFT_TURN
                              : roll < -TURN_ROLL_THRESHOLD_DEG ? RIGHT_TURN
                                                                : side;

    if (side != new_side) {
      finish_turn(run, orientation->timestamp_ms);
      start_turn(new_side, orientation->timestamp_ms);
    }

    if (side == NO_SIDE) goto exit;

    sample_in_turn(pitch, roll, g, heading);

  exit:
    pitch = 0;
    roll = 0;
    g = 0;
  }
}
