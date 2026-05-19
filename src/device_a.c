/**
 * @file device_a.c
 * @brief Master state-machine task. Polls B's state and reacts.
 *
 * See device_a.h for the transition table this implements.
 */

#include "device_a.h"

#include "FreeRTOS.h"
#include "task.h"

#include "logger.h"
#include "state_bus.h"

/* Poll period. Set to 200 ms so the human-visible reaction latency stays
 * under a quarter-second even at the worst case (B transitions just after
 * A polled). Smaller values would burn CPU; larger values would make the
 * sim feel sluggish in the log trace. */
#define A_POLL_PERIOD_MS    200

/* Number of consecutive FAULT polls that count as "persistent" and trigger
 * a reset request to Device B. At a 200 ms poll period, this is ~600 ms of
 * sustained FAULT before A intervenes — long enough to avoid resetting on a
 * single transient, short enough to feel responsive. */
#define A_FAULT_THRESHOLD   3

const char * device_a_name( DeviceAState_t state )
{
    switch( state )
    {
        case A_IDLE:       return "IDLE";
        case A_PROCESSING: return "PROCESSING";
        case A_ERROR:      return "ERROR";
    }
    return "?";
}

/**
 * @brief Apply a state change and log it. No-op if @p next equals @p current.
 *
 * @param current  Pointer to A's state variable. Updated in place.
 * @param next     The state to transition to.
 * @param observed The B-state that triggered this transition (for logging).
 */
static void transition( DeviceAState_t * current,
                        DeviceAState_t   next,
                        DeviceBState_t   observed )
{
    if( *current == next )
    {
        return;
    }
    logger_log( "DEV-A", "%s -> %s (B=%s)",
                device_a_name( *current ),
                device_a_name( next ),
                device_b_state_name( observed ) );
    *current = next;
}

void vDeviceATask( void * params )
{
    ( void ) params;

    DeviceAState_t state = A_IDLE;
    unsigned int   consecutive_fault = 0U;

    logger_log( "DEV-A", "starting in IDLE" );

    /* vTaskDelayUntil with a saved last-wake time gives a *fixed* period,
     * independent of how long this task's body took. That's what makes A's
     * transitions land on clean 200 ms boundaries (asserted by the pytest
     * polling-contract test). */
    const TickType_t period    = pdMS_TO_TICKS( A_POLL_PERIOD_MS );
    TickType_t       last_wake = xTaskGetTickCount();

    for( ;; )
    {
        vTaskDelayUntil( &last_wake, period );

        const DeviceBState_t b = state_bus_get_b();

        switch( state )
        {
            case A_IDLE:
                if( b == B_ACTIVE )
                {
                    transition( &state, A_PROCESSING, b );
                }
                else if( b == B_FAULT )
                {
                    consecutive_fault = 1U;
                    transition( &state, A_ERROR, b );
                }
                break;

            case A_PROCESSING:
                if( b == B_FAULT )
                {
                    consecutive_fault = 1U;
                    transition( &state, A_ERROR, b );
                }
                else if( b == B_SLEEP )
                {
                    transition( &state, A_IDLE, b );
                }
                break;

            case A_ERROR:
                if( b == B_FAULT )
                {
                    consecutive_fault++;
                    if( consecutive_fault >= A_FAULT_THRESHOLD )
                    {
                        /* Three consecutive FAULT polls — push a reset onto
                         * the bus and optimistically return to IDLE. If B
                         * hasn't yet processed the reset by A's next poll,
                         * we'll briefly bounce back to ERROR; one more
                         * iteration later, B's wakeup will honor the reset
                         * and the system recovers. The pytest fault-recovery
                         * test verifies the full sequence. */
                        logger_log( "DEV-A",
                                    "persistent FAULT (%u polls), issuing reset to Device B",
                                    consecutive_fault );
                        state_bus_request_reset();
                        consecutive_fault = 0U;
                        transition( &state, A_IDLE, b );
                    }
                }
                else
                {
                    /* B recovered (SLEEP or ACTIVE) without our intervention.
                     * Clear the counter and return to IDLE — A will pick up
                     * a fresh PROCESSING transition on the next poll if
                     * B is ACTIVE. */
                    consecutive_fault = 0U;
                    transition( &state, A_IDLE, b );
                }
                break;
        }
    }
}
