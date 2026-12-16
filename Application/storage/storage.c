/**
 * @file storage.c
 * @brief Persistent run storage: one TSDB entry (TSL) per run.
 *
 * An entry is the leading part of struct run: the header and turns[0 .. len-1].
 * The entry's timestamp is the run number (also stored in run->number): there is no RTC,
 * and the TSDB only needs strictly increasing timestamps, which a counter continued from
 * the last entry gives.
 */
#include "storage.h"

#include <stdbool.h>
#include <stddef.h>

#include "flashdb.h"
#include "logger/rtos_logf.h"
#include "processing/run_export.h"

#define SECTOR_SIZE (32u * 1024u) // multiple of the 2 KB flash page, must hold the largest run

_Static_assert(sizeof(struct run) + 1024u < SECTOR_SIZE, "a full run must fit one TSDB sector");

static struct fdb_tsdb tsdb;

/** @brief Bytes stored for a run with len turns. */
static size_t run_size(int len) { return offsetof(struct run, turns) + (size_t)len * sizeof(struct turn); }

/** @brief Completely written entries (an interrupted write stays FDB_TSL_PRE_WRITE). */
static bool is_stored(fdb_tsl_t tsl) {
  return tsl->status != FDB_TSL_UNUSED && tsl->status != FDB_TSL_PRE_WRITE && tsl->status != FDB_TSL_DELETED;
}

static fdb_time_t last_run_number(void) {
  fdb_time_t last = 0;
  fdb_tsdb_control(&tsdb, FDB_TSDB_CTRL_GET_LAST_TIME, &last);
  return last;
}

static fdb_time_t next_run_number(void) { return last_run_number() + 1; }

static bool count_run(fdb_tsl_t tsl, void *arg) {
  *(int *)arg += is_stored(tsl);
  return false;
}

int storage_init(void) {
  uint32_t sector_size = SECTOR_SIZE;
  fdb_tsdb_control(&tsdb, FDB_TSDB_CTRL_SET_SEC_SIZE, &sector_size);

  // max_len = full struct: a run with MAX_TURNS turns must fit
  fdb_err_t err = fdb_tsdb_init(&tsdb, "runs", "runs", next_run_number, sizeof(struct run), NULL);
  if (err != FDB_NO_ERR) {
    LOGF_ERR("storage: init failed (%d)\r\n", (int)err);
    return 1;
  }

  // One line only: this runs before the scheduler, a full log queue would block forever.
  int stored = 0;
  fdb_tsl_iter(&tsdb, count_run, &stored);
  LOGF_INF("storage: %d run(s) stored, last run %ld\r\n", stored, (long)last_run_number());
  return 0;
}

int storage_save_run(struct run *run) {
  if (run->len < 0 || run->len > MAX_TURNS) return 1;

  fdb_time_t number = next_run_number();
  run->number = (uint32_t)number;

  struct fdb_blob blob;
  fdb_err_t err = fdb_tsl_append_with_ts(&tsdb, fdb_blob_make(&blob, run, run_size(run->len)), number);
  if (err != FDB_NO_ERR) {
    LOGF_ERR("storage: saving run failed (%d)\r\n", (int)err);
    return 1;
  }
  LOGF_INF("storage: saved run %lu (%d turns)\r\n", (unsigned long)run->number, run->len);
  return 0;
}

static bool export_run(fdb_tsl_t tsl, void *arg) {
  int *exported = arg;
  if (!is_stored(tsl)) return false;

  struct fdb_blob blob;
  fdb_blob_make(&blob, &current_run, sizeof current_run); // never reads past the struct
  size_t size = fdb_blob_read((fdb_db_t)&tsdb, fdb_tsl_to_blob(tsl, &blob));

  // A size mismatch means the struct layout changed since the run was saved.
  bool valid = size >= run_size(0) && current_run.len >= 0 && current_run.len <= MAX_TURNS &&
               size == run_size(current_run.len);
  if (!valid) {
    LOGF_WRN("storage: run %ld has an unexpected size, skipped\r\n", (long)tsl->time);
    return false;
  }

  print_run();
  (*exported)++;
  return false; // continue with the next run
}

int storage_export_runs(void) {
  int exported = 0;
  fdb_tsl_iter(&tsdb, export_run, &exported);
  LOGF_OUT("storage: exported %d run(s)\r\n", exported);
  return exported;
}
