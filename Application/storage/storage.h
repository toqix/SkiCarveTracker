/**
 * @file storage.h
 * @brief Persistent run storage in internal flash (FlashDB time series database).
 *
 * Runs are kept until the database is full, then the oldest are overwritten.
 * Not thread-safe: the control state machine serialises saving (SAVING) and exporting (EXPORTING).
 */
#pragma once

#include "processing/turn_processing.h"

/**
 * @brief Open (or format on first boot) the run database. Call before the scheduler starts.
 *
 * @return 0 if successful, non-zero otherwise
 */
int storage_init(void);

/**
 * @brief Assign the next run number to run->number and append the run.
 *        Only the recorded turns (run->len) are written.
 *
 * @return 0 if successful, non-zero otherwise
 */
int storage_save_run(struct run *run);

/**
 * @brief Print every stored run (oldest first). Overwrites current_run.
 *
 * @return number of exported runs
 */
int storage_export_runs(void);
