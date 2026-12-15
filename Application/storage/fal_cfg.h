/**
 * @file fal_cfg.h
 * @brief FlashDB abstraction layer (FAL) configuration: flash devices and partitions.
 */
#pragma once

#define FAL_PRINTF(...) ((void)0) // see FDB_PRINT in fdb_cfg.h

extern const struct fal_flash_dev stm32l4_bank2;

#define FAL_FLASH_DEV_TABLE {&stm32l4_bank2}

#define FAL_PART_HAS_TABLE_CFG
#define FAL_PART_TABLE                                                                                                 \
  {                                                                                                                    \
    {FAL_PART_MAGIC_WORD, "runs", "stm32l4_bank2", 0, 256 * 1024, 0},                                                  \
  }
