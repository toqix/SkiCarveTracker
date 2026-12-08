#pragma once

#include <stdint.h>

// Control INPUT Events
#define EV_RUN_START  (1u << 0)  // run detection
#define EV_RUN_END    (1u << 1)  // run detection
#define EV_LIFT       (1u << 2)  // run detection: climbing
#define EV_LIFT_TOP   (1u << 3)  // run detection: no longer climbing
#define EV_BTN_L      (1u << 4)  // button ISR
#define EV_BTN_R      (1u << 5)  // button ISR
#define EV_BTN_BOTH   (1u << 6)  // button ISR
#define EV_CALIB_OK   (1u << 7)  // IMU task
#define EV_CALIB_FAIL (1u << 8)  // IMU task
#define EV_SAVED      (1u << 9)  // processing task
#define EV_EXPORTED   (1u << 10) // whoever prints

void control_post(uint32_t ev);          // xTaskNotify(task_control, ev, eSetBits)
void control_post_from_isr(uint32_t ev); // ...FromISR

// Control Output events called cmds sepcific to target task as this is recurring reuse the same events for multiple
// Commands use the top bits: bits 0..15 of a worker's notification value are free for task-local use
// (e.g. IMU INT1/INT2).

#define CMD_BEGIN     (1u << 31) // signal the task to start performing its task
#define CMD_END       (1u << 30) // signal the task to stop performing
#define CMD_CALIBRATE (1u << 29) // for now only for the IMU
