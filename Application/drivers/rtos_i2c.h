/**
 * @file rtos_i2c.h
 * @brief RTOS-safe I2C interface.
 * @author Veit Auckenthaler, 2026
 */
#pragma once
#include "FreeRTOS.h"
#include "i2c.h"
#include "task.h"
#include <stdint.h>

int rtos_spi2_setup(void);

int rtos_i2c_write(uint16_t devAddr, uint16_t memAddr, uint16_t memAddrSize, uint8_t *data, uint16_t len,
                   TickType_t wait_option);

int rtos_i2c_read(uint16_t devAddr, uint16_t memAddr, uint16_t memAddrSize, uint8_t *data, uint16_t len,
                  TickType_t wait_option);
