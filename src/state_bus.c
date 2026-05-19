/**
 * @file state_bus.c
 * @brief Implementation of the inter-device communication channel.
 *
 * See state_bus.h for the public contract. This file holds the only mutex
 * that protects Device B's published state and the only queue that carries
 * reset requests from A to B.
 */

#include "state_bus.h"

#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"

/* Module-private state. None of these are exposed in the header so callers
 * cannot bypass the mutex. */
static SemaphoreHandle_t s_b_state_mutex = NULL;
static QueueHandle_t     s_reset_queue   = NULL;
static DeviceBState_t    s_b_state       = B_SLEEP;

void state_bus_init( void )
{
    s_b_state_mutex = xSemaphoreCreateMutex();
    configASSERT( s_b_state_mutex != NULL );

    /* Length 1: one pending reset request is enough — A only ever wants B
     * to recover, not to queue up multiple resets. */
    s_reset_queue = xQueueCreate( 1, sizeof( uint8_t ) );
    configASSERT( s_reset_queue != NULL );

    s_b_state = B_SLEEP;
}

void state_bus_set_b( DeviceBState_t state )
{
    /* portMAX_DELAY blocks forever, but in practice the holder of this mutex
     * only ever does a single assignment — the wait time is bounded by that
     * one critical section. */
    xSemaphoreTake( s_b_state_mutex, portMAX_DELAY );
    s_b_state = state;
    xSemaphoreGive( s_b_state_mutex );
}

DeviceBState_t state_bus_get_b( void )
{
    DeviceBState_t snapshot;
    xSemaphoreTake( s_b_state_mutex, portMAX_DELAY );
    snapshot = s_b_state;
    xSemaphoreGive( s_b_state_mutex );
    return snapshot;
}

void state_bus_request_reset( void )
{
    const uint8_t token = 1U;
    /* Timeout 0 = non-blocking. If the queue is full, a reset is already
     * pending and the new request is silently dropped. */
    ( void ) xQueueSend( s_reset_queue, &token, 0 );
}

bool state_bus_check_reset( TickType_t ticks_to_wait )
{
    uint8_t token = 0U;
    return xQueueReceive( s_reset_queue, &token, ticks_to_wait ) == pdTRUE;
}
