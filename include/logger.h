/**
 * @file logger.h
 * @brief Async, serialized logging facility for the simulation.
 *
 * Producers (Device A, Device B, the shutdown task, main) call
 * @ref logger_log to enqueue a formatted line onto a length-32 FreeRTOS
 * queue. A single dedicated task (@ref vLoggerTask) drains the queue and
 * writes each line to stdout with @c printf, then flushes.
 *
 * Routing all output through one consumer prevents interleaved characters
 * from concurrent printf calls in multiple tasks, and demonstrates a third
 * application of FreeRTOS queues (alongside the reset queue in state_bus).
 *
 * @note The logger task should be created at a priority HIGHER than the
 *       device tasks so log lines drain promptly under load.
 */

#ifndef LOGGER_H
#define LOGGER_H

#include "FreeRTOS.h"
#include "portmacro.h"

/** Maximum length of the source-identifier string, including NUL. */
#define LOGGER_SOURCE_MAX 8

/** Maximum length of the formatted message body, including NUL. */
#define LOGGER_TEXT_MAX   96

/**
 * @brief A single log record carried over the logger queue.
 *
 * Captured by the producer at @c xTaskGetTickCount() time so the printed
 * tick reflects when the event happened, not when the logger drained it.
 */
typedef struct
{
    TickType_t tick;                       /**< Producer-side tick stamp. */
    char       source[ LOGGER_SOURCE_MAX ]; /**< E.g. "DEV-A", "DEV-B", "SYS". */
    char       text[ LOGGER_TEXT_MAX ];     /**< Formatted message body. */
} LogMsg_t;

/**
 * @brief Allocate the log queue. Call once from main() before
 *        vTaskStartScheduler.
 *
 * Aborts via configASSERT on allocation failure.
 */
void logger_init( void );

/**
 * @brief printf-style logging — formats and enqueues a message.
 *
 * Safe to call from any task. Uses a short (5 ms) send timeout: if the queue
 * is full the message is silently dropped, which is acceptable because the
 * simulation is not safety-critical and bursty output would otherwise stall
 * the producer.
 *
 * @param source Short identifier shown in the log prefix (truncated to
 *               LOGGER_SOURCE_MAX-1 characters).
 * @param fmt    printf-style format string.
 * @param ...    Format arguments. Final message truncated to LOGGER_TEXT_MAX.
 */
void logger_log( const char * source, const char * fmt, ... )
    __attribute__( ( format( printf, 2, 3 ) ) );

/**
 * @brief Logger task entry point. Blocks on the log queue forever; never
 *        returns.
 *
 * Pass to @c xTaskCreate. The task only calls @c printf and @c fflush —
 * no FreeRTOS API calls beyond @c xQueueReceive — so it is cheap to run.
 */
void vLoggerTask( void * params );

#endif /* LOGGER_H */
