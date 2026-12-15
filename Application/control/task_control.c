/**
 * @file task_control.c
 * @brief System state machine: receives events (task notification bits, see control.h),
 *        sends commands to the worker tasks and drives the LED feedback.
 *
 *   IDLE        --EV_RUN_START-->            RUN
 *   IDLE        --EV_BTN_R-->                CALIBRATING
 *   IDLE        --EV_BTN_L-->                EXPORTING
 *   IDLE        --EV_LIFT-->                 SLEEP
 *   RUN         --EV_RUN_END / any button--> SAVING
 *   CALIBRATING --EV_CALIB_OK / _FAIL-->     IDLE
 *   SAVING      --EV_SAVED-->                IDLE
 *   EXPORTING   --EV_EXPORTED-->             IDLE
 *   SLEEP       --EV_LIFT_TOP / any button-> IDLE
 *
 * Events that do not fit the current state are dropped.
 */
#include "task_control.h"

#include <stdbool.h>
#include <stdint.h>

#include "control.h"
#include "imu/task_imu.h"
#include "logger/rtos_logf.h"
#include "main.h"
#include "processing/task_processing.h"
#include "storage/storage.h"

#include "FreeRTOS.h"
#include "projdefs.h"
#include "task.h"
#include "timers.h"

#define STACK_SIZE 512

static TaskHandle_t task_control = 0;
static StaticTask_t task_control_tcb = {0};
static StackType_t task_control_stack[STACK_SIZE];

// ==== Events =================================================================

void control_post(uint32_t ev) {
  if (task_control == 0) return;
  xTaskNotify(task_control, ev, eSetBits);
}

void control_post_from_isr(uint32_t ev) {
  if (task_control == 0) return;
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xTaskNotifyFromISR(task_control, ev, eSetBits, &xHigherPriorityTaskWoken);
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

// ==== State ==================================================================

enum state {
  IDLE,
  CALIBRATING,
  RUN,
  SAVING,
  EXPORTING,
  SLEEP,
  STATE_COUNT,
};

static const char *const state_names[STATE_COUNT] = {
    [IDLE] = "IDLE",     [CALIBRATING] = "CALIBRATING", [RUN] = "RUN",
    [SAVING] = "SAVING", [EXPORTING] = "EXPORTING",     [SLEEP] = "SLEEP",
};

// Written only by the control task, read by the LED timer callback (single word -> atomic).
static volatile enum state state = IDLE;

// ==== LED Feedback ===========================================================
//
// One periodic software timer steps through 32-bit patterns: bit i = LED on during step i.
// One step is LED_STEP_MS long, so a pattern repeats every 32 * LED_STEP_MS = 3.2 s.
// LED1 shows the current state, LED2 shows the state or plays a one-shot result pattern.

#define LED_STEP_MS 100u
#define LED_STEPS   32u

struct led_pattern {
  uint32_t led1;
  uint32_t led2;
};

static const struct led_pattern state_patterns[STATE_COUNT] = {
    [IDLE] = {.led1 = 0x00000001u, .led2 = 0},        // short flash every 3.2 s
    [CALIBRATING] = {.led1 = 0x55555555u, .led2 = 0}, // fast blinking (5 Hz)
    [RUN] = {.led1 = 0x00FF00FFu, .led2 = 0},         // slow blinking (0.8 s on / 0.8 s off)
    [SAVING] = {.led1 = 0, .led2 = 0xFFFFFFFFu},      // LED2 on
    [EXPORTING] = {.led1 = 0, .led2 = 0xFFFFFFFFu},   // LED2 on
    [SLEEP] = {.led1 = 0, .led2 = 0},                 // off (timer is stopped anyway)
};

// One-shot result patterns, played once on LED2 (overrides the state pattern):
#define LED_RESULT_OK   0x00000015u // 3 short blinks
#define LED_RESULT_FAIL 0x000003FFu // 1 s on

static TimerHandle_t led_timer = 0;
static StaticTimer_t led_timer_buf;

// Only touched from the timer callback, except led_result which is set by the control task.
static uint32_t led_step = 0;
static volatile uint32_t led_result = 0; // 0 = no result pattern pending
static uint32_t led_result_step = 0;

static void led_write(bool led1, bool led2) {
  HAL_GPIO_WritePin(LED1_GPIO_Port, LED1_Pin, led1 ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED2_GPIO_Port, LED2_Pin, led2 ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void led_timer_callback(TimerHandle_t timer) {
  (void)timer;
  const struct led_pattern *p = &state_patterns[state];

  bool led1 = (p->led1 >> led_step) & 1u;
  bool led2 = (p->led2 >> led_step) & 1u;

  uint32_t result = led_result;
  if (result != 0) {
    led2 = (result >> led_result_step) & 1u;
    if (++led_result_step >= LED_STEPS) {
      led_result = 0;
      led_result_step = 0;
    }
  }

  led_write(led1, led2);
  led_step = (led_step + 1u) % LED_STEPS;
}

/** @brief Play a one-shot result pattern on LED2. */
static void led_show_result(uint32_t pattern) {
  led_result_step = 0;
  led_result = pattern;
}

// ==== Transitions ============================================================

static void set_state(enum state next) {
  LOGF_INF("control: %s -> %s\r\n", state_names[state], state_names[next]);

  if (next == SLEEP) {
    // No LED activity in sleep: stop the timer so it does not wake the MCU.
    xTimerStop(led_timer, 0);
    led_write(false, false);
  } else if (state == SLEEP) {
    xTimerStart(led_timer, 0);
  }

  state = next;
}

// ==== Waiting / Sleep ========================================================

// Time awake after each sleep, so the barometer can measure and run detection can react.
#define SLEEP_AWAKE_TIME pdMS_TO_TICKS(500)

/**
 * @brief Wait for the next events. In SLEEP the MCU spends the waiting time in Stop 2.
 *
 * @return event bits, 0 if nothing happened (only possible in SLEEP)
 */
static uint32_t wait_for_events(void) {
  uint32_t ev = 0;
  if (state == SLEEP) {
    sleep_STOP2(); // until a button is pressed or the RTC fires (max. 5 s)
    xTaskNotifyWait(0, UINT32_MAX, &ev, SLEEP_AWAKE_TIME);
  } else {
    xTaskNotifyWait(0, UINT32_MAX, &ev, portMAX_DELAY);
  }
  return ev;
}

// ==== Entry Point ============================================================

static void task_control_entry(void *args) {
  UNUSED(args);

  xTimerStart(led_timer, 0);
  LOGF_INF("control: started in %s\r\n", state_names[state]);

  bool lift_while_saving = false;

  while (1) {
    uint32_t ev = wait_for_events();

    switch (state) {
      case IDLE:
        if (ev & EV_RUN_START) {
          // processing first, so it is ready before the IMU produces samples
          xTaskNotify(task_processing, CMD_BEGIN, eSetBits);
          xTaskNotify(task_imu, CMD_BEGIN, eSetBits);
          set_state(RUN);
        } else if (ev & EV_BTN_R) {
          xTaskNotify(task_imu, CMD_CALIBRATE, eSetBits);
          set_state(CALIBRATING);
        } else if (ev & EV_BTN_L) {
          set_state(EXPORTING);
          storage_export_runs();
          control_post(EV_EXPORTED);
        } else if (ev & EV_LIFT) {
          set_state(SLEEP); // wait_for_events() now puts the MCU to sleep
        }
        break;

      case RUN:
        if (ev & (EV_RUN_END | EV_BTN_L | EV_BTN_R | EV_BTN_BOTH)) {
          // run end detected or any button pressed will stop the current run.
          // IMU first: processing then only has to drain what is left in the queue before saving.
          xTaskNotify(task_imu, CMD_END, eSetBits);
          xTaskNotify(task_processing, CMD_END, eSetBits);
          set_state(SAVING); // processing saves the run and posts EV_SAVED
        }
        break;

      case CALIBRATING:
        if (ev & EV_CALIB_OK) {
          led_show_result(LED_RESULT_OK);
          set_state(IDLE);
        } else if (ev & EV_CALIB_FAIL) {
          LOGF_WRN("control: calibration failed\r\n");
          led_show_result(LED_RESULT_FAIL);
          set_state(IDLE);
        }
        break;

      case SAVING:
        // The lift can start while the run is still being saved: handle it afterwards.
        if (ev & EV_LIFT) lift_while_saving = true;
        if (ev & EV_LIFT_TOP) lift_while_saving = false;
        if (ev & EV_SAVED) {
          set_state(IDLE);
          if (lift_while_saving) control_post(EV_LIFT);
          lift_while_saving = false;
        }
        break;

      case EXPORTING:
        if (ev & EV_EXPORTED) set_state(IDLE);
        break;

      case SLEEP:
        if (ev & (EV_LIFT_TOP | EV_BTN_L | EV_BTN_R | EV_BTN_BOTH)) {
          set_state(IDLE);
        } // anything else: keep sleeping
        break;

      default:
        break;
    }
  }
}

// ==== Setup ==================================================================

int task_control_setup(void) {
  led_timer = xTimerCreateStatic("led", pdMS_TO_TICKS(LED_STEP_MS), pdTRUE, 0, led_timer_callback, &led_timer_buf);
  if (led_timer == 0) return 1;

  // Higher priority than the workers (run detection/processing 1, barometer 2) so events are
  // handled promptly; below the IMU (5), which must keep up with the FIFO.
  task_control =
      xTaskCreateStatic(task_control_entry, "control", STACK_SIZE, 0, 3, task_control_stack, &task_control_tcb);
  if (task_control == 0) return 1;

  return 0;
}
