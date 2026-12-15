#pragma once

/**
 * @brief Creates the control task (system state machine) and the LED feedback timer.
 *        Call before the scheduler starts, after all worker tasks were set up.
 *
 * @return 0 if successful, non-zero otherwise
 */
int task_control_setup(void);

void sleep_STOP2(void);
