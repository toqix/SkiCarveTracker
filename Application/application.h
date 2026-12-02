/**
 * @file application.h
 * @brief Application entry point, called from main() after CubeMX init.
 */
#ifndef APPLICATION_H_
#define APPLICATION_H_

/**
 * @brief Creates all RTOS objects and starts the FreeRTOS scheduler.
 *
 * Never returns on success. Returns a non-zero error code if initialization
 * failed (main() then calls Error_Handler()).
 */
int app_main(void);

#endif /* APPLICATION_H_ */
