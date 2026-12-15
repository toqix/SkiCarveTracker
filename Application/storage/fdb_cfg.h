/**
 * @file fdb_cfg.h
 * @brief FlashDB configuration (included by the FlashDB sources).
 */
#pragma once

#define FDB_USING_TSDB
#define FDB_USING_FAL_MODE

// STM32L4 programs 64-bit double words, each only once between erases.
#define FDB_WRITE_GRAN 64

// FlashDB's printf would bypass the logger and write the UART directly: silence it,
// errors are reported through the return codes (see storage.c).
#define FDB_PRINT(...) ((void)0)
