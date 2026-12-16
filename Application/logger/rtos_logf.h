/**
 * @file rtos_logf.h
 * @brief RTOS Logging Infrastructure.
 * @author Veit Auckenthaler adapted from Philipp Schilk, 2023
 */
#ifndef RTOS_LOGF_H_
#define RTOS_LOGF_H_

// #### Available Logging Levels ###############################################

#define LOG_LEVEL_DBG 0x01
#define LOG_LEVEL_INF 0x02
#define LOG_LEVEL_WRN 0x03
#define LOG_LEVEL_ERR 0x04
#define LOG_LEVEL_OFF 0x05
#define LOG_LEVEL_OUT 0x06 // not a log message but requested output (run export): always printed

// Only messages with this level or higher are compiled in. OFF for the product, where no UART is
// connected; set it to LOG_LEVEL_DBG while debugging.
#ifndef LOG_LEVEL
#define LOG_LEVEL LOG_LEVEL_OFF
#endif

// #### Function ###############################################################

/**
 * @brief Logging function.
 *
 * @param level logging level. Must be LOG_LEVEL_x where x is DBG, INF, WRN, ERR or OUT.
 * @param fmt printf-style format string, followed by variables to insert.
 * @return 0 on success, non-zero otherwise.
 */
int rtos_logf(unsigned int level, char *fmt, ...) __attribute__((format(printf, 2, 3)));

// Filtered at compile time: a disabled message costs nothing, its arguments are not evaluated.
#define LOGF_AT(level, ...)                                                                                            \
  do {                                                                                                                 \
    if ((level) >= LOG_LEVEL) rtos_logf((level), __VA_ARGS__);                                                         \
  } while (0)

#define LOGF_DBG(...) LOGF_AT(LOG_LEVEL_DBG, __VA_ARGS__)
#define LOGF_INF(...) LOGF_AT(LOG_LEVEL_INF, __VA_ARGS__)
#define LOGF_WRN(...) LOGF_AT(LOG_LEVEL_WRN, __VA_ARGS__)
#define LOGF_ERR(...) LOGF_AT(LOG_LEVEL_ERR, __VA_ARGS__)
#define LOGF_OUT(...) LOGF_AT(LOG_LEVEL_OUT, __VA_ARGS__)

/**
 * @brief Initialize the logging system.
 *
 * @return 0 on success, non-zero otherwise.
 */
int rtos_logf_init(void);

#endif /* RTOS_LOGF_H_ */
