/**
 * @file rtos_hooks.c
 * @brief FreeRTOS application hooks.
 */

#include "FreeRTOS.h"
#include "task.h"

#if (configCHECK_FOR_STACK_OVERFLOW > 0)
/**
 * @brief Called by the kernel when a task overflowed its stack (Debug builds).
 *
 * Inspect `name` in the debugger to see which task needs a bigger stack.
 */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
  (void)task;
  (void)name;
  taskDISABLE_INTERRUPTS();
  __asm volatile("bkpt #0");
  for (;;) {
  }
}
#endif
