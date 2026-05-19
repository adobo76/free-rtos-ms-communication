/**
 * @file device_a.h
 * @brief Master device — observes Device B and reacts to its state.
 *
 * Device A runs as a FreeRTOS task at @c DEVICE_A_PRIORITY (see main.c). It
 * polls the state bus every 200 ms and applies the master transition table:
 *
 *      | A current   | B observed   | A next     | side effect                  |
 *      |-------------|--------------|------------|------------------------------|
 *      | IDLE        | ACTIVE       | PROCESSING | —                            |
 *      | IDLE        | FAULT        | ERROR      | start fault counter          |
 *      | PROCESSING  | SLEEP        | IDLE       | —                            |
 *      | PROCESSING  | FAULT        | ERROR      | start fault counter          |
 *      | ERROR       | FAULT        | ERROR      | counter++; if ≥3 → reset, IDLE |
 *      | ERROR       | SLEEP/ACTIVE | IDLE       | clear fault counter          |
 *
 * Persistent FAULT (3 consecutive polls = ~600 ms) triggers
 * @ref state_bus_request_reset. Per the spec, A does not receive any direct
 * notification from B — every reaction here is the result of a poll.
 */

#ifndef DEVICE_A_H
#define DEVICE_A_H

/** Master state machine — strictly increasing values for easy log ordering. */
typedef enum
{
    A_IDLE = 0,    /**< Default idle state; B is asleep or unknown.        */
    A_PROCESSING,  /**< Actively working; entered when B becomes ACTIVE.   */
    A_ERROR,       /**< Fault observed on B; A is monitoring for recovery.*/
} DeviceAState_t;

/**
 * @brief Human-readable name for a Device A state (for logging).
 * @param state One of the @ref DeviceAState_t values.
 * @return Pointer to a static C string. Never returns NULL.
 */
const char * device_a_name( DeviceAState_t state );

/**
 * @brief Device A task entry point. Pass to @c xTaskCreate.
 *
 * Runs forever, polling the state bus on a 200 ms period via
 * @c vTaskDelayUntil for jitter-free cadence.
 *
 * @param params Unused; pass NULL.
 */
void vDeviceATask( void * params );

#endif /* DEVICE_A_H */
