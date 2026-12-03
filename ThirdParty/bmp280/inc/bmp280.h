/**
 * @file bmp280.h
 * @brief Hardware independent driver for the Bosch BMP280 barometric pressure and temperature sensor.
 *
 * The sensor including the official C API where discontinued so this is a small non-complete driver for basic usage.
 * Register definitions follow the datasheet BST-BMP280-DS001-26 (Rev. 1.26), chapter 4 "Global memory map and
 * register description". Section and table numbers in the comments refer to this document.
 *
 * @author Veit Auckenthaler, 2026
 */
#pragma once
#include <stdint.h>

typedef enum {
  E_BMP280_SUCCESS = 0,
  E_BMP280_COM_ERROR,
  E_BMP280_ERROR,
} bmp280_err_t;

// HARDWARE REG KNOWN VALUES

/** @brief Datasheet 4.3.1: chip_id[7:0] read from @ref BMP280_REG_ID, readable as soon as power-on-reset finished. */
#define BMP280_REG_ID_VALUE 0x58
/** @brief Datasheet 4.3.2: Writing 0xB6 to @ref BMP280_REG_RESET triggers the complete power-on-reset procedure.
 * Other values have no effect. */
#define BMP280_REG_RESET_VALUE 0xB6
/** @brief Datasheet Table 21/22: Raw output (up / ut) when the measurement is skipped (osrs = 000). */
#define BMP280_SKIPPED_VALUE 0x80000

// HARDWARE REGISTERS
// Datasheet 4.1: Registers are 8 bit wide. Reserved registers should not be written to and their read value is
// undefined.

/** @brief Datasheet 4.3.1: Chip identification number. Read only, reset state 0x58. */
#define BMP280_REG_ID 0xD0
/** @brief Datasheet 4.3.2: Soft reset word. Write only, readout always 0x00. */
#define BMP280_REG_RESET 0xE0
/** @brief Datasheet 4.3.3: Two bits indicating the status of the device. Read only, see @ref bmp280_reg_status. */
#define BMP280_REG_STATUS 0xF3
/** @brief Datasheet 4.3.4: Data acquisition options. Read / write, see @ref bmp280_reg_ctrl_meas. */
#define BMP280_REG_CTRL_MEAS 0xF4
/** @brief Datasheet 4.3.5: Rate, filter and interface options. Read / write, see @ref bmp280_reg_config.
 * @warning Writes in normal mode may be ignored, in sleep mode they are not. */
#define BMP280_REG_CONFIG 0xF5

/** @brief Datasheet 4.3.6: up[19:12], MSB of raw pressure. Read only, reset state 0x80. */
#define BMP280_REG_PRESS_MSB 0xF7
/** @brief Datasheet 4.3.6: up[11:4], LSB of raw pressure. Read only. */
#define BMP280_REG_PRESS_LSB 0xF8
/** @brief Datasheet 4.3.6: up[3:0] in bits 7:4, XLSB of raw pressure. Read only, see @ref bmp280_reg_xlsb. */
#define BMP280_REG_PRESS_XLSB 0xF9
/** @brief Datasheet 4.3.7: ut[19:12], MSB of raw temperature. Read only, reset state 0x80. */
#define BMP280_REG_TEMP_MSB 0xFA
/** @brief Datasheet 4.3.7: ut[11:4], LSB of raw temperature. Read only. */
#define BMP280_REG_TEMP_LSB 0xFB
/** @brief Datasheet 4.3.7: ut[3:0] in bits 7:4, XLSB of raw temperature. Read only, see @ref bmp280_reg_xlsb. */
#define BMP280_REG_TEMP_XLSB 0xFC
/** @brief Number of data registers 0xF7…0xFC (press + temp), to be read in a single burst. */
#define BMP280_DATA_LEN 6

/** @brief Datasheet 3.11.2: First calibration register calib00. calib00…calib25 span 0xA1…0x88, read only. */
#define BMP280_REG_CALIB00 0x88
/** @brief Datasheet Table 17: Number of bytes holding dig_T1…dig_P9 (0x88…0x9F, 0xA0/0xA1 are reserved). */
#define BMP280_CALIB_LEN 24

// REGISTER TYPES

// STATUS REG

/** @brief Datasheet 4.3.3, Table 19: Register 0xF3 "status". */
struct bmp280_reg_status {
  /** @brief Datasheet: Automatically set to '1' when the NVM data are being copied to image registers and back to '0'
   * when the copying is done. The data are copied at power-on-reset and before every conversion. */
  uint8_t im_update : 1;
  uint8_t : 2;
  /** @brief Datasheet: Automatically set to '1' whenever a conversion is running and back to '0' when the results
   * have been transferred to the data registers. */
  uint8_t measuring : 1;
  uint8_t : 4;
};
_Static_assert(sizeof(struct bmp280_reg_status) == 1, "bmp280_reg_status must be one register wide");

// CTRL_MEAS REG

/** @brief Datasheet 3.6, Table 10: mode[1:0] settings. */
typedef enum : uint8_t {
  /** @brief Datasheet 3.6.1: Default after power-on-reset. No measurements, minimal power, all registers accessible. */
  BMP280_REG_CTRL_MEAS_MODE_SLEEP = 0,
  /** @brief Datasheet 3.6.2: Single measurement, then returns to sleep mode. Must be set again for the next one. */
  BMP280_REG_CTRL_MEAS_MODE_FORCED = 1,
  /** @brief Datasheet Table 10: 01 and 10 both select forced mode, equivalent to @ref BMP280_REG_CTRL_MEAS_MODE_FORCED.
   */
  BMP280_REG_CTRL_MEAS_MODE_FORCED_ALT = 2,
  /** @brief Datasheet 3.6.3: Continuously cycles between measurement and standby period t_standby (see @ref
   * bmp280_reg_config_t_sb). Recommended when using the IIR filter. */
  BMP280_REG_CTRL_MEAS_MODE_NORMAL = 3,
} bmp280_reg_ctrl_meas_mode;

/** @brief Datasheet Table 21 (osrs_p) / Table 22 (osrs_t): Oversampling settings, identical for both fields. */
typedef enum : uint8_t {
  /** @brief Measurement skipped, output set to @ref BMP280_SKIPPED_VALUE. */
  BMP280_REG_CTRL_MEAS_OSRS_SKIPPED = 0,
  BMP280_REG_CTRL_MEAS_OSRS_X1 = 1,  //!< Oversampling ×1
  BMP280_REG_CTRL_MEAS_OSRS_X2 = 2,  //!< Oversampling ×2
  BMP280_REG_CTRL_MEAS_OSRS_X4 = 3,  //!< Oversampling ×4
  BMP280_REG_CTRL_MEAS_OSRS_X8 = 4,  //!< Oversampling ×8
  BMP280_REG_CTRL_MEAS_OSRS_X16 = 5, //!< Oversampling ×16 (101 and all others)
} bmp280_reg_ctrl_meas_osrs;

/** @brief Datasheet 4.3.4, Table 20: Register 0xF4 "ctrl_meas". */
struct bmp280_reg_ctrl_meas {
  /** @brief Datasheet: Controls the power mode of the device. See chapter 3.6. */
  bmp280_reg_ctrl_meas_mode mode : 2;
  /** @brief Datasheet: Controls oversampling of pressure data. See chapter 3.3.1. */
  bmp280_reg_ctrl_meas_osrs osrs_p : 3;
  /** @brief Datasheet: Controls oversampling of temperature data. See chapter 3.3.2. */
  bmp280_reg_ctrl_meas_osrs osrs_t : 3;
};
_Static_assert(sizeof(struct bmp280_reg_ctrl_meas) == 1, "bmp280_reg_ctrl_meas must be one register wide");

// CONFIG REG

/** @brief Datasheet 3.6.3, Table 11: t_sb[2:0] settings, inactive duration t_standby in normal mode. */
typedef enum : uint8_t {
  BMP280_REG_CONFIG_T_SB_0_5MS = 0,  //!< t_standby 0.5 ms
  BMP280_REG_CONFIG_T_SB_62_5MS = 1, //!< t_standby 62.5 ms
  BMP280_REG_CONFIG_T_SB_125MS = 2,  //!< t_standby 125 ms
  BMP280_REG_CONFIG_T_SB_250MS = 3,  //!< t_standby 250 ms
  BMP280_REG_CONFIG_T_SB_500MS = 4,  //!< t_standby 500 ms
  BMP280_REG_CONFIG_T_SB_1000MS = 5, //!< t_standby 1000 ms
  BMP280_REG_CONFIG_T_SB_2000MS = 6, //!< t_standby 2000 ms
  BMP280_REG_CONFIG_T_SB_4000MS = 7, //!< t_standby 4000 ms
} bmp280_reg_config_t_sb;

/**
 * @brief Datasheet 3.3.3, Table 6: filter[2:0] settings, IIR filter coefficient.
 *
 * data_filtered = (data_filtered_old * (coefficient - 1) + data_ADC) / coefficient.
 * Writing the filter field resets the filter.
 * @note Table 6 lists only the coefficients, the bit encoding (000 off … 100 ×16) is the one of the discontinued
 * Bosch API.
 */
typedef enum : uint8_t {
  BMP280_REG_CONFIG_FILTER_OFF = 0, //!< Filter off, 1 sample to reach ≥75 % of step response
  BMP280_REG_CONFIG_FILTER_2 = 1,   //!< Coefficient 2, 2 samples to reach ≥75 % of step response
  BMP280_REG_CONFIG_FILTER_4 = 2,   //!< Coefficient 4, 5 samples to reach ≥75 % of step response
  BMP280_REG_CONFIG_FILTER_8 = 3,   //!< Coefficient 8, 11 samples to reach ≥75 % of step response
  BMP280_REG_CONFIG_FILTER_16 = 4,  //!< Coefficient 16, 22 samples to reach ≥75 % of step response
} bmp280_reg_config_filter;

/** @brief Datasheet 4.3.5, Table 23: Register 0xF5 "config". */
struct bmp280_reg_config {
  /** @brief Datasheet: Enables 3-wire SPI interface when set to '1'. See chapter 5.3. */
  uint8_t spi3w_en : 1;
  uint8_t : 1;
  /** @brief Datasheet: Controls the time constant of the IIR filter. See chapter 3.3.3. */
  bmp280_reg_config_filter filter : 3;
  /** @brief Datasheet: Controls inactive duration t_standby in normal mode. See chapter 3.6.3. */
  bmp280_reg_config_t_sb t_sb : 3;
};
_Static_assert(sizeof(struct bmp280_reg_config) == 1, "bmp280_reg_config must be one register wide");

// PRESS / TEMP XLSB REGS

/** @brief Datasheet 4.3.6 Table 24 / 4.3.7 Table 25: Registers 0xF9 "press_xlsb" and 0xFC "temp_xlsb". */
struct bmp280_reg_xlsb {
  uint8_t : 4;
  /** @brief Datasheet: Contains the XLSB part up[3:0] / ut[3:0] of the raw measurement output data. Contents depend on
   * the oversampling resolution, see Table 4 / 5. */
  uint8_t xlsb : 4;
};
_Static_assert(sizeof(struct bmp280_reg_xlsb) == 1, "bmp280_reg_xlsb must be one register wide");

// CALIBRATION REGS

/**
 * @brief Datasheet 3.11.2, Table 17: Compensation parameters in calib00…calib23 (0x88…0x9F).
 *
 * Programmed into NVM during production. Each word is a 16 bit value stored LSB first (LSB at the lower address)
 * in two's complement.
 */
struct bmp280_calib {
  uint16_t dig_T1; //!< 0x88 / 0x89, unsigned short
  int16_t dig_T2;  //!< 0x8A / 0x8B, signed short
  int16_t dig_T3;  //!< 0x8C / 0x8D, signed short
  uint16_t dig_P1; //!< 0x8E / 0x8F, unsigned short
  int16_t dig_P2;  //!< 0x90 / 0x91, signed short
  int16_t dig_P3;  //!< 0x92 / 0x93, signed short
  int16_t dig_P4;  //!< 0x94 / 0x95, signed short
  int16_t dig_P5;  //!< 0x96 / 0x97, signed short
  int16_t dig_P6;  //!< 0x98 / 0x99, signed short
  int16_t dig_P7;  //!< 0x9A / 0x9B, signed short
  int16_t dig_P8;  //!< 0x9C / 0x9D, signed short
  int16_t dig_P9;  //!< 0x9E / 0x9F, signed short
};
_Static_assert(sizeof(struct bmp280_calib) == BMP280_CALIB_LEN, "bmp280_calib must match calib00…calib23");

// DEVICE HANDLE

/**
 * @brief Device Handle struct.
 * Represents a single physical device. Holds the hardware-specific interface functions,
 * and the device's calibration data.
 */
struct bmp280_handle {
  // === Interface function pointers. Required. ===
  /**
   * @brief Device-specific read-register functions
   * @warning Required!
   *
   * Datasheet 5.2.2 / 5.3.2: Multiple byte reads use a single register address which is auto-incremented.
   *
   * @param reg_adr Register address at which to start reading.
   * @param n Number of registers to read.
   * @param buf Buffer to store results.
   * @return @ref E_BMP280_SUCCESS if read was successful, otherwise @ref E_BMP280_COM_ERROR.
   */
  bmp280_err_t (*read_regs)(uint8_t reg_adr, uint32_t n, uint8_t *buf);

  /**
   * @brief Device-specific write-register function
   * @warning Required!
   *
   * Datasheet 5.2.1 / 5.3.1: Writes are not auto-incremented (multiple byte writes need address / data pairs),
   * so the driver only ever writes a single register.
   *
   * @param reg_adr Register address to write.
   * @param val Value to write.
   * @return @ref E_BMP280_SUCCESS if write was successful, otherwise @ref E_BMP280_COM_ERROR.
   */
  bmp280_err_t (*write_reg)(uint8_t reg_adr, uint8_t val);

  // === Device state. Filled by the driver. ===
  /** @brief Compensation parameters, filled by @ref bmp280_read_calib. */
  struct bmp280_calib calib;
};

// PUBLIC LIBRARY FUNCTIONS

/**
 * @brief Read register 0xD0 "id" (Datasheet 4.3.1).
 *
 * Readable as soon as the device finished the power-on-reset (t_startup = 2 ms, Datasheet Table 2). Compare against
 * @ref BMP280_REG_ID_VALUE to verify communication and the device type.
 *
 * @param h Device handle.
 * @param id Output, chip_id[7:0].
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_read_id(struct bmp280_handle *h, uint8_t *id);

/**
 * @brief Soft reset: write @ref BMP280_REG_RESET_VALUE to register 0xE0 "reset" (Datasheet 4.3.2).
 *
 * The device is reset using the complete power-on-reset procedure, all settings return to their reset state
 * (sleep mode). Afterwards wait until @ref bmp280_reg_status.im_update reads '0' (see @ref bmp280_read_status)
 * before accessing the device again.
 *
 * @param h Device handle.
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_soft_reset(struct bmp280_handle *h);

/**
 * @brief Read the compensation parameters (Datasheet 3.11.2) into the handle.
 *
 * Burst reads calib00…calib23 (0x88…0x9F). The values are fixed in NVM, so this is needed only once.
 *
 * @pre The interface function pointers of @p h are set.
 * @param h Device handle, @ref bmp280_handle.calib is written.
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_read_calib(struct bmp280_handle *h);

/**
 * @brief Write register 0xF4 "ctrl_meas" (Datasheet 4.3.4): oversampling and power mode.
 *
 * Setting the mode to forced or normal starts measuring. For a next forced measurement this has to be written again.
 *
 * @param h Device handle.
 * @param ctrl_meas Register content to write.
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_set_ctrl_meas(struct bmp280_handle *h, struct bmp280_reg_ctrl_meas ctrl_meas);

/**
 * @brief Write register 0xF5 "config" (Datasheet 4.3.5): standby time, IIR filter and 3-wire SPI.
 *
 * @warning Datasheet: Writes in normal mode may be ignored, in sleep mode they are not. Write this while the device is
 * in sleep mode, i.e. before @ref bmp280_set_ctrl_meas starts measuring.
 * @note Datasheet 3.3.3: Writing the filter field resets the IIR filter.
 *
 * @param h Device handle.
 * @param config Register content to write.
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_set_config(struct bmp280_handle *h, struct bmp280_reg_config config);

/**
 * @brief Read register 0xF3 "status" (Datasheet 4.3.3).
 *
 * Use @ref bmp280_reg_status.measuring to wait for a forced measurement and @ref bmp280_reg_status.im_update to wait
 * for the NVM copy after power-on-reset or soft reset.
 *
 * @param h Device handle.
 * @param status Output, register content.
 * @return @ref E_BMP280_SUCCESS on success, otherwise @ref E_BMP280_COM_ERROR.
 */
bmp280_err_t bmp280_read_status(struct bmp280_handle *h, struct bmp280_reg_status *status);

/**
 * @brief Read and compensate the latest temperature and pressure measurement.
 *
 * Burst reads the data registers 0xF7…0xFC (Datasheet 3.9, 3.10: only a single burst guarantees both values belong
 * to the same measurement) and applies the integer compensation formulas (Datasheet 3.11.3), temperature first as
 * it provides t_fine for the pressure compensation.
 *
 * @pre @ref bmp280_read_calib was successful.
 * @param h Device handle.
 * @param temp_centi_c Output, temperature in 0.01 °C (e.g. 5123 = 51.23 °C).
 * @param press_q24_8 Output, pressure in Pa as unsigned Q24.8 (e.g. 24674867 / 256 = 96386.2 Pa).
 * @return @ref E_BMP280_SUCCESS on success, @ref E_BMP280_COM_ERROR on a bus error, @ref E_BMP280_ERROR if a
 *         measurement was skipped (raw value @ref BMP280_SKIPPED_VALUE).
 */
bmp280_err_t bmp280_read(struct bmp280_handle *h, int32_t *temp_centi_c, uint32_t *press_q24_8);
