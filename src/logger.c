/**
 * @file logger.c
 * @brief Implementation of the async logger.
 *
 * One queue, one consumer task, many producers. See logger.h for the
 * public contract.
 */

#include "logger.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

/* Depth of the log queue. 32 slots absorbs short bursts (e.g. A's reset
 * sequence emits three log lines in quick succession from two tasks) while
 * keeping memory use modest at sizeof(LogMsg_t) ≈ 112 bytes × 32 ≈ 3.5 KiB. */
#define LOG_QUEUE_LENGTH 32

static QueueHandle_t s_log_queue = NULL;

void logger_init( void )
{
    s_log_queue = xQueueCreate( LOG_QUEUE_LENGTH, sizeof( LogMsg_t ) );
    configASSERT( s_log_queue != NULL );
}

void logger_log( const char * source, const char * fmt, ... )
{
    /* Tolerate calls that arrive before logger_init() runs — useful if a
     * fatal hook fires very early in startup. */
    if( s_log_queue == NULL )
    {
        return;
    }

    LogMsg_t msg;
    msg.tick = xTaskGetTickCount();

    if( source != NULL )
    {
        strncpy( msg.source, source, LOGGER_SOURCE_MAX - 1U );
        msg.source[ LOGGER_SOURCE_MAX - 1U ] = '\0';
    }
    else
    {
        msg.source[ 0 ] = '\0';
    }

    va_list args;
    va_start( args, fmt );
    ( void ) vsnprintf( msg.text, LOGGER_TEXT_MAX, fmt, args );
    va_end( args );

    /* 5 ms = 5 ticks at our 1 kHz tick rate. Long enough to ride out a
     * single logger drain cycle, short enough that a wedged consumer can't
     * pin a producer indefinitely. */
    ( void ) xQueueSend( s_log_queue, &msg, pdMS_TO_TICKS( 5 ) );
}

void vLoggerTask( void * params )
{
    ( void ) params;

    LogMsg_t msg;
    for( ;; )
    {
        /* portMAX_DELAY: park here until a producer sends. */
        if( xQueueReceive( s_log_queue, &msg, portMAX_DELAY ) == pdTRUE )
        {
            ( void ) printf( "[tick=%6llu][%-5s] %s\n",
                             ( unsigned long long ) msg.tick,
                             msg.source,
                             msg.text );
            /* Flush per line so output appears live even when stdout is
             * piped (e.g. through `tee` or into a pytest capture). */
            fflush( stdout );
        }
    }
}
