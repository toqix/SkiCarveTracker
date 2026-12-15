/**
 * @file fal_flash_stm32l4.c
 * @brief FAL flash driver for bank 2 of the STM32L476RG internal flash.
 *
 * Bank 2 holds no code (see STM32L476xx_FLASH.ld), so erasing/programming it
 * does not stall execution from bank 1 (read-while-write).
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "fal.h"
#include "main.h"

#define BANK2_ADDR 0x08080000u // 1 MB device: bank 2 is the upper 512 KB
#define BANK2_SIZE (512u * 1024u)

static int flash_read(long offset, uint8_t *buf, size_t size) {
  memcpy(buf, (const void *)(BANK2_ADDR + (uint32_t)offset), size);
  return (int)size;
}

static int flash_write(long offset, const uint8_t *buf, size_t size) {
  uint32_t addr = BANK2_ADDR + (uint32_t)offset;
  if (addr % 8u != 0) return -1; // FDB_WRITE_GRAN 64 keeps writes double-word aligned

  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS); // stale flags would make the next program fail

  int result = (int)size;
  for (size_t i = 0; i < size; i += 8, addr += 8) {
    uint64_t word = UINT64_MAX; // pad a partial last double word with erased bytes
    memcpy(&word, buf + i, size - i < 8 ? size - i : 8);

    // Leave all-0xFF words erased so they can still be programmed later.
    bool ok = word == UINT64_MAX || HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, word) == HAL_OK;
    if (!ok || *(volatile const uint64_t *)addr != word) {
      result = -1;
      break;
    }
  }

  HAL_FLASH_Lock();
  return result;
}

static int flash_erase(long offset, size_t size) {
  FLASH_EraseInitTypeDef erase = {
      .TypeErase = FLASH_TYPEERASE_PAGES,
      .Banks = FLASH_BANK_2,
      .Page = (uint32_t)offset / FLASH_PAGE_SIZE, // page index within bank 2
      .NbPages = (size + FLASH_PAGE_SIZE - 1) / FLASH_PAGE_SIZE,
  };
  uint32_t page_error = 0;

  HAL_FLASH_Unlock();
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
  HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&erase, &page_error);
  HAL_FLASH_Lock();

  return status == HAL_OK ? (int)size : -1;
}

const struct fal_flash_dev stm32l4_bank2 = {
    .name = "stm32l4_bank2",
    .addr = BANK2_ADDR,
    .len = BANK2_SIZE,
    .blk_size = FLASH_PAGE_SIZE,
    .ops = {.init = NULL, .read = flash_read, .write = flash_write, .erase = flash_erase},
    .write_gran = 64,
};
