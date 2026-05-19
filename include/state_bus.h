/**
 * @file state_bus.h
 * @brief Inter-device communication channel between Device A (master) and
 *        Device B (slave).
 *
 * The state bus owns the FreeRTOS primitives that A and B use to exchange
 * information:
 *
 *   - A mutex-protected snapshot of Device B's current state. Device B writes
 *     it on every transition; Device A reads it on its 200 ms poll loop.
 *     Per the spec, B does NOT directly notify A — polling this snapshot is
 *     A's only way to learn about B.
 *
 *   - A length-1 reset queue. Device A enqueues a reset token when it detects
 *     a persistent FAULT on B; Device B drains the queue non-blockingly each
 *     wakeup and, if a reset is pending, forces itself to SLEEP.
 *
 * All functions in this module are safe to call from any FreeRTOS task once
 * @ref state_bus_init has run on the main thread before vTaskStartScheduler.
 */

#ifndef STATE_BUS_H
#define STATE_BUS_H

#include <stdbool.h>
#include "FreeRTOS.h"
#include "portmacro.h"

/* Pulls in DeviceBState_t — defined alongside the device itself, since the
 * type logically belongs to Device B even though the transport (this module)
 * carries it. */
#include "device_b.h"

/**
 * @brief Allocate the mutex and reset queue, and prime the cached B-state to
 *        SLEEP. Must be called once from main() BEFORE vTaskStartScheduler().
 *
 * Aborts via configASSERT on allocation failure (heap_4 exhausted).
 */
void state_bus_init( void );

/**
 * @brief Publish a new Device B state under the bus mutex.
 *
 * Called by Device B's task on every transition (including the initial SLEEP
 * publication during task startup).
 *
 * @param state The new state to store.
 */
void state_bus_set_b( DeviceBState_t state );

/**
 * @brief Read the most recently published Device B state under the bus mutex.
 *
 * Called by Device A's task on every poll (every 200 ms).
 *
 * @return The latest state Device B published.
 */
DeviceBState_t state_bus_get_b( void );

/**
 * @brief Enqueue a reset token for Device B. Non-blocking.
 *
 * Called by Device A after it observes three consecutive FAULT polls. If a
 * reset is already pending in the length-1 queue, the duplicate is dropped —
 * one reset is enough.
 */
void state_bus_request_reset( void );

/**
 * @brief Non-blocking (or briefly blocking) check for a pending reset.
 *
 * Called by Device B at the top of each wakeup. Pass @p ticks_to_wait as 0
 * for a true non-blocking check; pass a positive value to block (B currently
 * passes 0 and relies on its own 500 ms wakeup period for cadence).
 *
 * @param ticks_to_wait How long to wait for a reset token, in FreeRTOS ticks.
 * @return @c true if a reset token was consumed, @c false otherwise.
 */
bool state_bus_check_reset( TickType_t ticks_to_wait );

#endif /* STATE_BUS_H */
