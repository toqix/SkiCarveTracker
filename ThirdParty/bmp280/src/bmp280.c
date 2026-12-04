/**
 * @file bmp280.c
 * @brief Hardware independent driver for the Bosch BMP280 barometric pressure and temperature sensor.
 * @author Veit Auckenthaler, 2026
 */
#include "bmp280.h"
#include <stdint.h>

// ======== Private helpers ====================================================

/** @brief Combine two calibration bytes, stored LSB first (Datasheet 3.11.2), to an unsigned 16 bit word. */
static uint16_t calib_u16(const uint8_t *buf) { return (uint16_t)(buf[0] | (buf[1] << 8)); }

/** @brief Combine two calibration bytes, stored LSB first (Datasheet 3.11.2), to a signed 16 bit word. */
static int16_t calib_s16(const uint8_t *buf) { return (int16_t)calib_u16(buf); }

/** @brief Assemble a 20 bit raw value from its _msb, _lsb and _xlsb registers (Datasheet 4.3.6 / 4.3.7). */
static int32_t raw_20bit(const uint8_t *buf) {
  struct bmp280_reg_xlsb xlsb;
  *(uint8_t *)&xlsb = buf[2];
  return (int32_t)(((uint32_t)buf[0] << 12) | ((uint32_t)buf[1] << 4) | xlsb.xlsb);
}

// Compensation formulas, Datasheet 3.11.3 (rev. 1.1 of the reference code), copied as is.
// Note: The formulas left-shift negative signed values, which GCC defines as arithmetic shift.

/**
 * @brief Datasheet 3.11.3: Temperature compensation, 32 bit integer.
 * @param c Calibration data.
 * @param adc_T Raw temperature ut.
 * @param t_fine Output, fine resolution temperature carried over to @ref compensate_p.
 * @return Temperature in 0.01 °C.
 */
static int32_t compensate_t(const struct bmp280_calib *c, int32_t adc_T, int32_t *t_fine) {
  int32_t var1, var2;
  var1 = ((((adc_T >> 3) - ((int32_t)c->dig_T1 << 1))) * ((int32_t)c->dig_T2)) >> 11;
  var2 = (((((adc_T >> 4) - ((int32_t)c->dig_T1)) * ((adc_T >> 4) - ((int32_t)c->dig_T1))) >> 12) *
          ((int32_t)c->dig_T3)) >>
         14;
  *t_fine = var1 + var2;
  return (*t_fine * 5 + 128) >> 8;
}

/**
 * @brief Datasheet 3.11.3: Pressure compensation, 64 bit integer.
 * @param c Calibration data.
 * @param adc_P Raw pressure up.
 * @param t_fine Fine resolution temperature from @ref compensate_t.
 * @return Pressure in Pa as unsigned Q24.8, 0 if the calculation would divide by zero.
 */
static uint32_t compensate_p(const struct bmp280_calib *c, int32_t adc_P, int32_t t_fine) {
  int64_t var1, var2, p;
  var1 = ((int64_t)t_fine) - 128000;
  var2 = var1 * var1 * (int64_t)c->dig_P6;
  var2 = var2 + ((var1 * (int64_t)c->dig_P5) << 17);
  var2 = var2 + (((int64_t)c->dig_P4) << 35);
  var1 = ((var1 * var1 * (int64_t)c->dig_P3) >> 8) + ((var1 * (int64_t)c->dig_P2) << 12);
  var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)c->dig_P1) >> 33;
  if (var1 == 0) {
    return 0; // avoid exception caused by division by zero
  }
  p = 1048576 - adc_P;
  p = (((p << 31) - var2) * 3125) / var1;
  var1 = (((int64_t)c->dig_P9) * (p >> 13) * (p >> 13)) >> 25;
  var2 = (((int64_t)c->dig_P8) * p) >> 19;
  p = ((p + var1 + var2) >> 8) + (((int64_t)c->dig_P7) << 4);
  return (uint32_t)p;
}

static bmp280_err_t bmp280_read_calib(struct bmp280_handle *h) {
  uint8_t buf[BMP280_CALIB_LEN];
  bmp280_err_t err = h->read_regs(BMP280_REG_CALIB00, BMP280_CALIB_LEN, buf);
  if (err != E_BMP280_SUCCESS) {
    return err;
  }

  // Datasheet Table 17: register pairs 0x88/0x89 … 0x9E/0x9F
  h->calib.dig_T1 = calib_u16(&buf[0]);
  h->calib.dig_T2 = calib_s16(&buf[2]);
  h->calib.dig_T3 = calib_s16(&buf[4]);
  h->calib.dig_P1 = calib_u16(&buf[6]);
  h->calib.dig_P2 = calib_s16(&buf[8]);
  h->calib.dig_P3 = calib_s16(&buf[10]);
  h->calib.dig_P4 = calib_s16(&buf[12]);
  h->calib.dig_P5 = calib_s16(&buf[14]);
  h->calib.dig_P6 = calib_s16(&buf[16]);
  h->calib.dig_P7 = calib_s16(&buf[18]);
  h->calib.dig_P8 = calib_s16(&buf[20]);
  h->calib.dig_P9 = calib_s16(&buf[22]);
  return E_BMP280_SUCCESS;
}

// ======== Public functions ===================================================

bmp280_err_t bmp280_init(struct bmp280_handle *h, struct bmp280_reg_ctrl_meas ctrl_meas,
                         struct bmp280_reg_config config) {
  bmp280_err_t err = E_BMP280_SUCCESS;
  // check device id
  uint8_t id = 0;
  err = h->read_regs(BMP280_REG_ID, 1, &id);
  if (err != E_BMP280_SUCCESS) return err;

  if (id != BMP280_REG_ID_VALUE) return E_BMP280_UNKNOWN_DEVICE;

  // reset device

  err = h->write_reg(BMP280_REG_RESET, BMP280_REG_RESET_VALUE);
  if (err != E_BMP280_SUCCESS) return err;

  struct bmp280_reg_status stat = {0};
  do {
    err = bmp280_read_status(h, &stat);
    if (err != E_BMP280_SUCCESS) return err;
  } while (stat.im_update != 0);

  // read calibration
  err = bmp280_read_calib(h);
  if (err != E_BMP280_SUCCESS) return err;

  // apply config
  err = bmp280_set_config(h, config);
  if (err != E_BMP280_SUCCESS) return err;

  err = bmp280_set_ctrl_meas(h, ctrl_meas);
  if (err != E_BMP280_SUCCESS) return err;

  return E_BMP280_SUCCESS;
}

bmp280_err_t bmp280_set_ctrl_meas(struct bmp280_handle *h, struct bmp280_reg_ctrl_meas ctrl_meas) {
  return h->write_reg(BMP280_REG_CTRL_MEAS, *(uint8_t *)&ctrl_meas);
}

bmp280_err_t bmp280_set_config(struct bmp280_handle *h, struct bmp280_reg_config config) {
  uint8_t val = *(uint8_t *)&config;
  val &= 0xFDU; // Datasheet 4.1: bit 1 is reserved, do not write to it
  return h->write_reg(BMP280_REG_CONFIG, val);
}

bmp280_err_t bmp280_read_status(struct bmp280_handle *h, struct bmp280_reg_status *status) {
  return h->read_regs(BMP280_REG_STATUS, 1, (uint8_t *)status);
}

bmp280_err_t bmp280_read(struct bmp280_handle *h, int32_t *temp_centi_c, uint32_t *press_q24_8) {
  // Datasheet 3.9 / 3.10: single burst read 0xF7…0xFC, so both values belong to the same measurement.
  uint8_t buf[BMP280_DATA_LEN];
  bmp280_err_t err = h->read_regs(BMP280_REG_PRESS_MSB, BMP280_DATA_LEN, buf);
  if (err != E_BMP280_SUCCESS) {
    return err;
  }

  int32_t adc_P = raw_20bit(&buf[BMP280_REG_PRESS_MSB - BMP280_REG_PRESS_MSB]);
  int32_t adc_T = raw_20bit(&buf[BMP280_REG_TEMP_MSB - BMP280_REG_PRESS_MSB]);
  if (adc_P == BMP280_SKIPPED_VALUE || adc_T == BMP280_SKIPPED_VALUE) {
    return E_BMP280_ERROR;
  }

  // Temperature first: it provides t_fine for the pressure compensation.
  int32_t t_fine;
  *temp_centi_c = compensate_t(&h->calib, adc_T, &t_fine);
  *press_q24_8 = compensate_p(&h->calib, adc_P, t_fine);
  if (*press_q24_8 == 0) {
    return E_BMP280_ERROR; // division by zero in compensate_p, i.e. invalid calibration data
  }
  return E_BMP280_SUCCESS;
}
