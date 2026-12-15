/**
 * @file sleep.c
 * @brief Puts the MCU into Stop 2 and restores clocks and time bases afterwards.
 *
 * Wake-up sources: BTN_L (EXTI0), BTN_R (EXTI1) and the RTC wake-up timer (EXTI20, every 5 s).
 */
#include "task_control.h"

#include <stdbool.h>
#include <stdint.h>

#include "i2c.h"
#include "logger/rtos_logf.h"
#include "main.h"
#include "rtc.h"
#include "spi.h"
#include "usart.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

// Only these EXTI lines may wake the MCU:
#define WAKEUP_LINES (EXTI_IMR1_IM0 | EXTI_IMR1_IM1 | EXTI_IMR1_IM20)

// Give up on sleeping if a bus or the logger is still busy after this time:
#define IDLE_TIMEOUT pdMS_TO_TICKS(200)

#define MS_PER_DAY (24u * 60u * 60u * 1000u)

extern void SystemClock_Config(void); // main.c (generated)

extern SemaphoreHandle_t mutex_spi2; // rtos_spi.c
extern SemaphoreHandle_t mutex_i2c;  // rtos_i2c.c
extern SemaphoreHandle_t mutex_log;  // rtos_logf.c
extern QueueHandle_t queue_log;      // rtos_logf.c
extern TaskHandle_t task_log;        // rtos_logf.c

/** @brief RTC time of day in ms. Resolution is 1/256 s (~4 ms). */
static uint32_t rtc_time_ms(void) {
  RTC_TimeTypeDef t = {0};
  RTC_DateTypeDef d = {0};
  HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
  HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN); // must follow GetTime, unlocks the shadow registers

  uint32_t seconds = (t.Hours * 60u + t.Minutes) * 60u + t.Seconds;
  // SubSeconds counts down from SecondFraction to 0:
  return seconds * 1000u + (t.SecondFraction - t.SubSeconds) * 1000u / (t.SecondFraction + 1u);
}

/** @brief Wait until every queued log message has left the UART. Caller must hold mutex_log. */
static bool log_drain(void) {
  for (TickType_t waited = 0; waited < IDLE_TIMEOUT; waited++) {
    // The log task must be blocked as well: it could hold a chunk it has not started to send yet.
    if (uxQueueMessagesWaiting(queue_log) == 0 && eTaskGetState(task_log) == eBlocked &&
        huart2.gState == HAL_UART_STATE_READY) {
      return true;
    }
    vTaskDelay(1);
  }
  return false;
}

/**
 * @brief Enter Stop 2 and restore the clocks after wake-up.
 *
 * Call with interrupts disabled (PRIMASK) and both ticks stopped.
 *
 * @return time spent asleep in ms
 */
static uint32_t stop2_enter_and_restore(void) {
  // Peripherals without Stop 2 support must be disabled before entry (RM0351).
  __HAL_UART_DISABLE(&huart2);
  __HAL_SPI_DISABLE(&hspi2); // the HAL enables it again on the next transfer
  __HAL_I2C_DISABLE(&hi2c1);

  const uint32_t imr1 = EXTI->IMR1;
  const uint32_t imr2 = EXTI->IMR2;
  EXTI->IMR1 = WAKEUP_LINES;
  EXTI->IMR2 = 0;

  const uint32_t start_ms = rtc_time_ms();

  __DSB();
  HAL_PWREx_EnterSTOP2Mode(PWR_STOPENTRY_WFI); // <- sleeps here
  __ISB();

  // After Stop 2 the MCU runs from the 4 MHz MSI with the PLL off. If an interrupt was already
  // pending, WFI did not stop anything and the PLL is still running.
  if (__HAL_RCC_GET_SYSCLK_SOURCE() != RCC_SYSCLKSOURCE_STATUS_PLLCLK) {
    SystemClock_Config();
  }

  // The RTC shadow registers are stale after Stop, wait until they were copied again:
  __HAL_RTC_WRITEPROTECTION_DISABLE(&hrtc);
  HAL_RTC_WaitForSynchro(&hrtc);
  __HAL_RTC_WRITEPROTECTION_ENABLE(&hrtc);
  const uint32_t slept_ms = (rtc_time_ms() + MS_PER_DAY - start_ms) % MS_PER_DAY; // handles midnight

  EXTI->IMR1 = imr1;
  EXTI->IMR2 = imr2;

  __HAL_I2C_ENABLE(&hi2c1);
  __HAL_UART_ENABLE(&huart2);

  return slept_ms;
}

/**
 * @brief Sleep in Stop 2 until a button is pressed or the RTC wake-up timer fires.
 *
 * Must be called from the control task, outside of any critical section. Returns without sleeping
 * if an event for the control task is already pending or if a bus / the logger does not get idle.
 * A button that ended the sleep arrives as a normal EV_BTN_x event.
 */
void sleep_STOP2(void) {
  // 1. Own all peripherals, so that no transfer is cut off by the stopped clocks.
  bool have_spi = xSemaphoreTake(mutex_spi2, IDLE_TIMEOUT) == pdTRUE;
  bool have_i2c = have_spi && xSemaphoreTake(mutex_i2c, IDLE_TIMEOUT) == pdTRUE;
  bool have_log = have_i2c && xSemaphoreTake(mutex_log, IDLE_TIMEOUT) == pdTRUE;
  bool idle = have_log && log_drain();

  if (idle) {
    uint32_t slept_ms = 0;

    // 2. No task switches from here on, then stop both time bases. Interrupts are still enabled, so
    //    a tick that is already pending is handled now and can not end the sleep immediately.
    vTaskSuspendAll();
    HAL_SuspendTick();                          // TIM6: HAL tick
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // SysTick: RTOS tick
    __DSB();
    __ISB();

    // 3. PRIMASK instead of taskENTER_CRITICAL(): an interrupt masked by PRIMASK still ends WFI,
    //    one masked by BASEPRI does not and the MCU would never wake up.
    __disable_irq();

    // Skip the sleep if an event (e.g. a button) came in after the caller last checked:
    if (ulTaskNotifyValueClear(NULL, 0) == 0) {
      slept_ms = stop2_enter_and_restore();
      uwTick += slept_ms; // HAL tick
    }

    // 4. Restart both time bases. The interrupt that woke us runs at __enable_irq().
    SysTick->VAL = 0;
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
    HAL_ResumeTick();
    __enable_irq();
    xTaskResumeAll();

    // 5. RTOS tick: replay the missed ticks, so delays that expired during the sleep end now.
    xTaskCatchUpTicks(pdMS_TO_TICKS(slept_ms));
  }

  if (have_log) xSemaphoreGive(mutex_log);
  if (have_i2c) xSemaphoreGive(mutex_i2c);
  if (have_spi) xSemaphoreGive(mutex_spi2);

  if (!idle) LOGF_WRN("sleep: peripherals busy, not sleeping\r\n");
}
