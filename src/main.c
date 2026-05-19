/**
 * @file main.c
 * @brief Simulation entry point.
 *
 * Wires up the four FreeRTOS tasks that make up the simulation, parses CLI
 * flags, seeds the PRNG, and starts the scheduler.
 *
 * Tasks (in creation order — also the order they should appear in logs):
 *   - "logger"   highest priority — drains the log queue to stdout.
 *   - "device-b" mid priority    — autonomous slave; rolls transitions.
 *   - "device-a" mid priority    — master; polls B and reacts.
 *   - "shutdown" idle+1, only when --duration is set — exits cleanly after N ms.
 *
 * The logger runs above the device tasks so that log output drains promptly
 * even when both devices are running back-to-back. The two devices share a
 * priority — they don't compete for the same shared data (the bus mutex
 * handles that) and time-slicing keeps them fair.
 *
 * Also implements the two required application hooks
 * (@c vApplicationStackOverflowHook, @c vApplicationMallocFailedHook).
 * @c vApplicationGetIdleTaskMemory and @c vApplicationGetTimerTaskMemory are
 * NOT defined here — the kernel provides them when
 * @c configKERNEL_PROVIDED_STATIC_MEMORY is set in FreeRTOSConfig.h.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "FreeRTOS.h"
#include "task.h"

#include "device_a.h"
#include "device_b.h"
#include "logger.h"
#include "state_bus.h"

/* Priority layout. Logger sits above the devices so its drain runs promptly;
 * the shutdown task sits just above the idle task so it doesn't disturb the
 * devices while waiting out the run duration. */
#define LOGGER_TASK_PRIORITY  ( tskIDLE_PRIORITY + 3 )
#define DEVICE_A_PRIORITY     ( tskIDLE_PRIORITY + 2 )
#define DEVICE_B_PRIORITY     ( tskIDLE_PRIORITY + 2 )
#define SHUTDOWN_PRIORITY     ( tskIDLE_PRIORITY + 1 )

/* Stack sizes in *words* (configSTACK_DEPTH_TYPE = size_t). Each is generous
 * for what these tasks actually do (mostly printf + a few queue calls), but
 * configCHECK_FOR_STACK_OVERFLOW = 2 in FreeRTOSConfig.h will catch any
 * overrun anyway. */
#define LOGGER_STACK_WORDS    ( configMINIMAL_STACK_SIZE * 2 )
#define DEVICE_STACK_WORDS    ( configMINIMAL_STACK_SIZE * 2 )
#define SHUTDOWN_STACK_WORDS  ( configMINIMAL_STACK_SIZE * 2 )

/**
 * @brief Parameters passed by reference to the shutdown task.
 *
 * Kept in a file-scope static so the address remains valid for the lifetime
 * of the task even though main()'s stack unwinds when the scheduler starts.
 */
typedef struct
{
    // 1 Tick = 1 ms
    TickType_t ticks;
} ShutdownParams_t;

static ShutdownParams_t s_shutdown_params;

/**
 * @brief Shutdown task: sleep, log, drain, exit(0).
 *
 * Spawned only when the user passes @c --duration N. Lets bounded test runs
 * (pytest, CI) terminate cleanly instead of needing the parent to SIGTERM.
 */
static void vShutdownTask( void * params )
{
    const ShutdownParams_t * p = ( const ShutdownParams_t * ) params;
    vTaskDelay( p->ticks );
    logger_log( "SYS", "shutdown after %llu ticks", ( unsigned long long ) p->ticks );
    /* 50 ms = enough for the logger to drain any queued messages from this
     * task and the devices before we yank the process out from under them. */
    vTaskDelay( pdMS_TO_TICKS( 50 ) );
    fflush( stdout );
    exit( 0 );
}

/** Print CLI usage to stderr. */
static void usage( const char * argv0 )
{
    fprintf( stderr,
             "Usage: %s [--seed N] [--duration MS]\n"
             "  --seed N        seed for rand() (default: time(NULL))\n"
             "  --duration MS   exit cleanly after MS milliseconds (default: run forever)\n",
             argv0 );
}

/**
 * @brief Program entry point. Parses CLI, builds tasks, starts scheduler.
 *
 * Returns nonzero on bad arguments. On success the scheduler is started and
 * this function never returns under normal operation — termination is
 * orchestrated by either Ctrl-C (no --duration) or the shutdown task's
 * exit(0) call.
 */
int main( int argc, char ** argv )
{
    unsigned int  seed        = ( unsigned int ) time( NULL );
    unsigned long duration_ms = 0UL;

    /* Hand-rolled flag parsing — small enough that pulling in getopt would
     * be overkill, and we want consistent behavior between Linux and any
     * future Windows build. */
    for( int i = 1; i < argc; i++ )
    {
        if( ( strcmp( argv[ i ], "--seed" ) == 0 ) && ( i + 1 < argc ) )
        {
            seed = ( unsigned int ) strtoul( argv[ ++i ], NULL, 10 );
        }
        else if( ( strcmp( argv[ i ], "--duration" ) == 0 ) && ( i + 1 < argc ) )
        {
            duration_ms = strtoul( argv[ ++i ], NULL, 10 );
        }
        else if( ( strcmp( argv[ i ], "-h" ) == 0 ) || ( strcmp( argv[ i ], "--help" ) == 0 ) )
        {
            usage( argv[ 0 ] );
            return 0;
        }
        else
        {
            fprintf( stderr, "unrecognized argument: %s\n", argv[ i ] );
            usage( argv[ 0 ] );
            return 2;
        }
    }

    srand( seed );

    /* IPC primitives must exist before any task that uses them is created. */
    state_bus_init();
    logger_init();

    BaseType_t ok;

    ok = xTaskCreate( vLoggerTask,  "logger",   LOGGER_STACK_WORDS, NULL, LOGGER_TASK_PRIORITY, NULL );
    configASSERT( ok == pdPASS );

    ok = xTaskCreate( vDeviceBTask, "device-b", DEVICE_STACK_WORDS, NULL, DEVICE_B_PRIORITY, NULL );
    configASSERT( ok == pdPASS );

    ok = xTaskCreate( vDeviceATask, "device-a", DEVICE_STACK_WORDS, NULL, DEVICE_A_PRIORITY, NULL );
    configASSERT( ok == pdPASS );

    if( duration_ms > 0UL )
    {
        s_shutdown_params.ticks = pdMS_TO_TICKS( duration_ms );
        ok = xTaskCreate( vShutdownTask, "shutdown", SHUTDOWN_STACK_WORDS,
                          &s_shutdown_params, SHUTDOWN_PRIORITY, NULL );
        configASSERT( ok == pdPASS );
    }

    printf( "FreeRTOS master/slave simulation starting "
            "(seed=%u, duration_ms=%lu) [Ctrl-C to exit]\n",
            seed, duration_ms );
    fflush( stdout );

    vTaskStartScheduler();

    /* Unreachable on the POSIX port unless something goes very wrong (e.g.
     * scheduler failed to start). The infinite loop keeps the linker from
     * complaining about a missing return value on noreturn-style flow. */
    for( ;; )
    {
    }
    return 0;
}

/**
 * @brief Required by configCHECK_FOR_STACK_OVERFLOW > 0. Loud failure.
 *
 * Called by the kernel from a context where almost nothing is safe — we
 * print to stderr (unbuffered) and abort the process so the failure is
 * unmistakable in test logs.
 */
void vApplicationStackOverflowHook( TaskHandle_t task, char * name )
{
    ( void ) task;
    fprintf( stderr, "FATAL: stack overflow in task '%s'\n", name );
    fflush( stderr );
    abort();
}

/**
 * @brief Required by configUSE_MALLOC_FAILED_HOOK = 1. Loud failure.
 *
 * Fires when pvPortMalloc() returns NULL — meaning the heap_4 region
 * configured by configTOTAL_HEAP_SIZE is exhausted. Abort rather than
 * limp along with half-created tasks.
 */
void vApplicationMallocFailedHook( void )
{
    fprintf( stderr, "FATAL: pvPortMalloc() returned NULL (heap exhausted)\n" );
    fflush( stderr );
    abort();
}
