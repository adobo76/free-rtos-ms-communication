/**
 * @file device_b.h
 * @brief Slave device — autonomous state machine, reset-on-demand.
 *
 * Device B runs as a FreeRTOS task at @c DEVICE_B_PRIORITY (see main.c).
 * It wakes every 500 ms and rolls a pseudo-random transition:
 *
 *      SLEEP   : 70% stay, 30% → ACTIVE
 *      ACTIVE  : 60% stay, 30% → SLEEP, 10% → FAULT
 *      FAULT   : sticks forever — only a reset clears it
 *
 * Before applying the random roll, B drains the reset queue
 * (@ref state_bus_check_reset). If a reset is pending, B forces SLEEP and
 * logs the recovery, bypassing the dice this cycle.
 *
 * @note B does NOT signal A in any way. A learns about B only by polling
 *       the state-bus snapshot that B writes via @ref state_bus_set_b.
 */

#ifndef DEVICE_B_H
#define DEVICE_B_H

/** Slave state machine. */
typedef enum
{
    B_SLEEP  = 0,  /**< Idle / quiescent. Initial state.                  */
    B_ACTIVE,      /**< Doing work; A should transition to PROCESSING.    */
    B_FAULT,       /**< Persistent fault. Cleared only by a reset from A. */
} DeviceBState_t;

/**
 * @brief Human-readable name for a Device B state (for logging).
 * @param state One of the @ref DeviceBState_t values.
 * @return Pointer to a static C string. Never returns NULL.
 */
const char * device_b_state_name( DeviceBState_t state );

/**
 * @brief Device B task entry point. Pass to @c xTaskCreate.
 *
 * Runs forever on a 500 ms cadence. Calls @c srand-style determinism is
 * controlled by the @c --seed CLI flag handled in main().
 *
 * @param params Unused; pass NULL.
 */
void vDeviceBTask( void * params );

#endif /* DEVICE_B_H */
