/*
 * FreeRTOS configuration for the master/slave state-machine simulation
 * running on the POSIX (Linux) port of FreeRTOS Kernel V11.2.0.
 *
 * Tailored from FreeRTOS-Kernel/examples/template_configuration/FreeRTOSConfig.h.
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* The POSIX port doesn't drive ticks from a derived clock, but the kernel
 * still wants a value here. Anything non-zero works. */
#define configCPU_CLOCK_HZ                          ( ( unsigned long ) 1000000000 )

/* 1000 Hz tick → 1 ms per tick, so pdMS_TO_TICKS(N) yields exactly N ticks. */
#define configTICK_RATE_HZ                          ( ( TickType_t ) 1000 )

#define configUSE_PREEMPTION                        1
#define configUSE_TIME_SLICING                      1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION     0
#define configUSE_TICKLESS_IDLE                     0
#define configMAX_PRIORITIES                        5
#define configMINIMAL_STACK_SIZE                    256
#define configMAX_TASK_NAME_LEN                     16
#define configTICK_TYPE_WIDTH_IN_BITS               TICK_TYPE_WIDTH_64_BITS
#define configIDLE_SHOULD_YIELD                     1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES       1
#define configQUEUE_REGISTRY_SIZE                   0
#define configENABLE_BACKWARD_COMPATIBILITY         0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS     0
#define configUSE_MINI_LIST_ITEM                    1
#define configSTACK_DEPTH_TYPE                      size_t
#define configMESSAGE_BUFFER_LENGTH_TYPE            size_t
#define configHEAP_CLEAR_MEMORY_ON_FREE             1
#define configSTATS_BUFFER_MAX_LENGTH               0xFFFF
#define configUSE_NEWLIB_REENTRANT                  0

/* Software timers — not used by this simulation. */
#define configUSE_TIMERS                            0

/* Event groups / stream buffers — not used. Disable to keep the build lean. */
#define configUSE_EVENT_GROUPS                      0
#define configUSE_STREAM_BUFFERS                    0

/* Memory allocation: dynamic via heap_4, plus static for the kernel-provided
 * idle and timer task buffers. 32 KiB is plenty for three small tasks. */
#define configSUPPORT_STATIC_ALLOCATION             1
#define configSUPPORT_DYNAMIC_ALLOCATION            1
#define configTOTAL_HEAP_SIZE                       ( ( size_t ) ( 32 * 1024 ) )
#define configAPPLICATION_ALLOCATED_HEAP            0
#define configSTACK_ALLOCATION_FROM_SEPARATE_HEAP   0
#define configENABLE_HEAP_PROTECTOR                 0

/* Hooks: only stack-overflow and malloc-failed are implemented in main.c.
 * The kernel itself supplies idle/timer task memory hooks. */
#define configUSE_IDLE_HOOK                         0
#define configUSE_TICK_HOOK                         0
#define configUSE_MALLOC_FAILED_HOOK                1
#define configUSE_DAEMON_TASK_STARTUP_HOOK          0
#define configUSE_SB_COMPLETED_CALLBACK             0
#define configCHECK_FOR_STACK_OVERFLOW              2
#define configKERNEL_PROVIDED_STATIC_MEMORY         1

/* Run-time stats / trace — not used. */
#define configGENERATE_RUN_TIME_STATS               0
#define configUSE_TRACE_FACILITY                    0
#define configUSE_STATS_FORMATTING_FUNCTIONS        0

/* Co-routines — deprecated, off. */
#define configUSE_CO_ROUTINES                       0
#define configMAX_CO_ROUTINE_PRIORITIES             1

#define configASSERT( x )                                                      \
    if( ( x ) == 0 )                                                           \
    {                                                                          \
        taskDISABLE_INTERRUPTS();                                              \
        for( ; ; )                                                             \
        {                                                                      \
        }                                                                      \
    }

/* SMP — single core. */
#define configNUMBER_OF_CORES                       1

/* Features we use. */
#define configUSE_TASK_NOTIFICATIONS                1
#define configUSE_MUTEXES                           1
#define configUSE_RECURSIVE_MUTEXES                 0
#define configUSE_COUNTING_SEMAPHORES               1
#define configUSE_QUEUE_SETS                        0
#define configUSE_APPLICATION_TASK_TAG              0
#define configUSE_POSIX_ERRNO                       0

#define INCLUDE_vTaskPrioritySet                    1
#define INCLUDE_uxTaskPriorityGet                   1
#define INCLUDE_vTaskDelete                         1
#define INCLUDE_vTaskSuspend                        1
#define INCLUDE_vTaskDelayUntil                     1
#define INCLUDE_vTaskDelay                          1
#define INCLUDE_xTaskGetSchedulerState              1
#define INCLUDE_xTaskGetCurrentTaskHandle           1
#define INCLUDE_uxTaskGetStackHighWaterMark         0
#define INCLUDE_xTaskGetIdleTaskHandle              0
#define INCLUDE_eTaskGetState                       0
#define INCLUDE_xTimerPendFunctionCall              0
#define INCLUDE_xTaskAbortDelay                     0
#define INCLUDE_xTaskGetHandle                      0
#define INCLUDE_xTaskResumeFromISR                  0

#endif /* FREERTOS_CONFIG_H */
