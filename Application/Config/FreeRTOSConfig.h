/**
 * @file FreeRTOSConfig.h
 * @brief FreeRTOS kernel configuration (V11.1, Cortex-M4F, STM32L476 @ 80 MHz).
 *
 * Reference: https://www.freertos.org/a00110.html
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "task_priorities.h"

/* Only C code may see these (FreeRTOSConfig.h is also included by port asm). */
#if defined(__GNUC__) && !defined(__ASSEMBLER__)
#include <stdint.h>
#include "main.h"
extern uint32_t SystemCoreClock;
#endif

/* ==== Scheduler ========================================================== */

#define configUSE_PREEMPTION                    1 /* higher prio task preempts immediately    */
#define configUSE_TIME_SLICING                  1 /* round-robin between equal prio tasks      */
#define configIDLE_SHOULD_YIELD                 1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1 /* CLZ based, requires MAX_PRIORITIES <= 32  */
#define configUSE_TICKLESS_IDLE                 0

#define configCPU_CLOCK_HZ    (SystemCoreClock)
#define configTICK_RATE_HZ    ((TickType_t)1000) /* 1 ms tick -> pdMS_TO_TICKS is exact */
#define configMAX_PRIORITIES  8
#define configMINIMAL_STACK_SIZE ((uint16_t)128) /* in words (4 bytes) */
#define configMAX_TASK_NAME_LEN 16
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS

/* ==== Memory ============================================================= */

/* Static allocation only: every task / queue / semaphore uses memory you
 * provide (xTaskCreateStatic, xQueueCreateStatic, ...). Deterministic and the
 * linker tells you if RAM runs out. To use xTaskCreate() instead, set
 * configSUPPORT_DYNAMIC_ALLOCATION to 1, add portable/MemMang/heap_4.c to
 * ThirdParty/FreeRTOS and set configTOTAL_HEAP_SIZE. */
#define configSUPPORT_STATIC_ALLOCATION     1
#define configSUPPORT_DYNAMIC_ALLOCATION    0
#define configKERNEL_PROVIDED_STATIC_MEMORY 1 /* kernel supplies idle/timer task memory */

/* ==== Features =========================================================== */

#define configUSE_MUTEXES             1
#define configUSE_RECURSIVE_MUTEXES   1
#define configUSE_COUNTING_SEMAPHORES 1
#define configUSE_QUEUE_SETS          0
#define configUSE_TASK_NOTIFICATIONS  1
#define configQUEUE_REGISTRY_SIZE     8 /* names queues in the debugger */
#define configUSE_CO_ROUTINES         0
#define configUSE_NEWLIB_REENTRANT    0 /* set to 1 if several tasks use printf/malloc */

/* Software timers (timer service task) */
#define configUSE_TIMERS             1
#define configTIMER_TASK_PRIORITY    PRIO_TIMER
#define configTIMER_QUEUE_LENGTH     10
#define configTIMER_TASK_STACK_DEPTH (configMINIMAL_STACK_SIZE * 2)

/* ==== Hooks & debugging ================================================== */

#define configUSE_IDLE_HOOK          0
#define configUSE_TICK_HOOK          0
#define configUSE_MALLOC_FAILED_HOOK 0
#define configUSE_TRACE_FACILITY     1 /* task lists / states for debugger RTOS views */
#define configRECORD_STACK_HIGH_ADDRESS 1

#ifdef DEBUG
/* Stack overflow detection, see vApplicationStackOverflowHook() */
#define configCHECK_FOR_STACK_OVERFLOW 2
/* Halt on kernel asserts (DEBUG is defined by CubeMX's CMake for Debug builds) */
#define configASSERT(x)                                                                            \
  do {                                                                                             \
    if ((x) == 0) {                                                                                \
      taskDISABLE_INTERRUPTS();                                                                    \
      __asm volatile("bkpt #0"); /* stops here when a debugger is attached */                      \
      for (;;) {                                                                                   \
      }                                                                                            \
    }                                                                                              \
  } while (0)
#else
#define configCHECK_FOR_STACK_OVERFLOW 0
#endif

/* ==== Optional API functions ============================================= */

#define INCLUDE_vTaskPrioritySet            1
#define INCLUDE_uxTaskPriorityGet           1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_xTaskDelayUntil             1
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_xTaskGetSchedulerState      1 /* needed by SysTick_Handler in stm32l4xx_it.c */
#define INCLUDE_xTaskGetCurrentTaskHandle   1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetIdleTaskHandle      1
#define INCLUDE_eTaskGetState               1
#define INCLUDE_xTimerPendFunctionCall      1
#define INCLUDE_xSemaphoreGetMutexHolder    1

/* ==== Cortex-M interrupt priorities ====================================== */
/*
 * STM32L4 has 4 priority bits (0 = highest, 15 = lowest), NVIC group 4.
 *
 *   0 .. 4  : never masked by the kernel, must NOT call any FreeRTOS API
 *   5 .. 15 : may call the ...FromISR() API functions
 *
 * Configure ISR priorities accordingly in CubeMX (NVIC tab).
 */
#ifdef __NVIC_PRIO_BITS
#define configPRIO_BITS __NVIC_PRIO_BITS
#else
#define configPRIO_BITS 4
#endif

#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5

#define configKERNEL_INTERRUPT_PRIORITY      (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

/* ==== Handler mapping ==================================================== */
/*
 * SVC and PendSV are owned by FreeRTOS (CubeMX does not generate them, see
 * NVIC -> Code generation). SysTick is shared with the HAL time base: CubeMX
 * generates SysTick_Handler() which calls HAL_IncTick() and, in its USER CODE
 * section, xPortSysTickHandler() once the scheduler runs.
 */
#define vPortSVCHandler    SVC_Handler
#define xPortPendSVHandler PendSV_Handler

#endif /* FREERTOS_CONFIG_H */
