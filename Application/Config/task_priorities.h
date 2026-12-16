/**
 * @file task_priorities.h
 * @brief Priorities of all tasks in one place. Higher number = more important, 0 = idle task.
 *
 * Ordered by deadline: the less time a task may be late, the higher its priority.
 */
#ifndef TASK_PRIORITIES_H_
#define TASK_PRIORITIES_H_

#define PRIO_IMU           5 // every ~42 ms, the sensor FIFO must not overflow
#define PRIO_PROCESSING    4 // every ~42 ms, imu_queue must not overflow. Must stay below the IMU (set_tick_anchor())
#define PRIO_CONTROL       3 // buttons and state changes
#define PRIO_BAROMETER     2 // every 1 s
#define PRIO_RUN_DETECTION 2 // every 1 s, after the barometer
#define PRIO_TIMER         1 // software timers: only the LED patterns
#define PRIO_LOG           1 // UART output

#endif /* TASK_PRIORITIES_H_ */
