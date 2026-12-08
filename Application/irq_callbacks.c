/**
 * @file irq_callbacks.c
 * @brief HAL interrupt callbacks, dispatched to the application modules.
 *
 * The HAL defines these callbacks as weak functions. Defining them here keeps
 * all interrupt logic out of the CubeMX generated files. Each callback may only
 * be defined once in the whole program, so every module that needs it gets a
 * small hook that is called from here.
 */

#include "control/control.h"
#include "main.h"

#include "imu/task_imu.h"

/**
 * @brief Called by HAL_GPIO_EXTI_IRQHandler() for every EXTI pin that fired.
 *
 * IMU_INT1 (PA12) and IMU_INT2 (PA11) share EXTI15_10_IRQHandler.
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
  switch (GPIO_Pin) {
    case IMU_INT1_Pin:
      task_imu_int1_from_isr();
      break;
    case IMU_INT2_Pin:
      task_imu_int2_from_isr();
      break;
    case BTN_L_Pin:
      control_post_from_isr(EV_BTN_L);
      break;
    case BTN_R_Pin:
      control_post_from_isr(EV_BTN_R);
      break;
    default:
      break;
  }
}
