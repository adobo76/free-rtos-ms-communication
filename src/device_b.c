/**
 * @file device_b.c
 * @brief Slave state-machine task. Transitions autonomously; resets on demand.
 *
 * See device_b.h for the probabilistic transition table.
 */

#include "device_b.h"

#include <stdlib.h>

#include "FreeRTOS.h"
#include "task.h"

#include "logger.h"
#include "state_bus.h"

/* Wakeup period. 500 ms is long enough that each transition is clearly
 * visible in the log trace (B doesn't spam) and short enough that the
 * scenarios still play out in a few seconds of wall-clock time. */
#define B_TICK_PERIOD_MS 500

const char * device_b_state_name( DeviceBState_t state )
{
    switch( state )
    {
        case B_SLEEP:  return "SLEEP";
        case B_ACTIVE: return "ACTIVE";
        case B_FAULT:  return "FAULT";
    }
    return "?";
}

/**
 * @brief Roll the next state from the current one.
 *
 * Probability table (see device_b.h for the rationale):
 *   - SLEEP : 70% stay, 30% → ACTIVE
 *   - ACTIVE: 60% stay, 30% → SLEEP, 10% → FAULT
 *   - FAULT : sticks; the caller is responsible for resets
 *
 * Uses libc @c rand() seeded in main(); pinning the seed via @c --seed
 * makes the entire sequence reproducible for the pytest suite.
 *
 * @param current The current state.
 * @return The state to move to (which may be the same as @p current).
 */
static DeviceBState_t next_state( DeviceBState_t current )
{
    const int roll = rand() % 100;

    switch( current )
    {
        case B_SLEEP:
            return ( roll < 70 ) ? B_SLEEP : B_ACTIVE;

        case B_ACTIVE:
            if( roll < 60 )      return B_ACTIVE;
            else if( roll < 90 ) return B_SLEEP;
            else                 return B_FAULT;

        case B_FAULT:
            /* FAULT is sticky — only state_bus_check_reset() can clear it. */
            return B_FAULT;
    }
    return current;
}

/**
 * @brief Apply a state change, log it, and publish to the state bus.
 *        No-op if @p next equals @p current.
 *
 * Publication via @ref state_bus_set_b is what makes the new state visible
 * to Device A's next poll.
 *
 * @param current Pointer to B's state variable. Updated in place.
 * @param next    The state to transition to.
 * @param cause   Tag printed in the log line ("auto" or "reset").
 */
static void transition( DeviceBState_t * current,
                        DeviceBState_t   next,
                        const char *     cause )
{
    if( *current == next )
    {
        return;
    }
    logger_log( "DEV-B", "%s -> %s (%s)",
                device_b_state_name( *current ),
                device_b_state_name( next ),
                cause );
    *current = next;
    state_bus_set_b( next );
}

void vDeviceBTask( void * params )
{
    ( void ) params;

    DeviceBState_t state = B_SLEEP;

    /* Publish initial state immediately so Device A doesn't see a stale or
     * zero value on its very first poll. */
    state_bus_set_b( state );
    logger_log( "DEV-B", "starting in SLEEP" );

    const TickType_t period    = pdMS_TO_TICKS( B_TICK_PERIOD_MS );
    TickType_t       last_wake = xTaskGetTickCount();

    for( ;; )
    {
        vTaskDelayUntil( &last_wake, period );

        /* Drain any pending reset request before rolling the next state.
         * A timeout of 0 ticks = a true non-blocking poll. */
        if( state_bus_check_reset( 0 ) )
        {
            transition( &state, B_SLEEP, "reset" );
            continue;
        }

        const DeviceBState_t next = next_state( state );
        transition( &state, next, "auto" );
    }
}
