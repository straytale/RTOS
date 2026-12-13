/*
 * FreeRTOSConfig.h - application configuration for the RTOS example project.
 *
 * Target: FreeRTOS-Kernel V11.1.0, GCC_POSIX port (Linux / WSL2 host
 * simulation). Based on the FreeRTOS template_configuration and the
 * Posix_GCC demo configuration, trimmed to what this example needs.
 *
 * Items that must be reviewed when retargeting to real hardware:
 *   - configCPU_CLOCK_HZ / configTICK_RATE_HZ (clock source differs)
 *   - configMINIMAL_STACK_SIZE and per-task stack sizes (in StackType_t
 *     words; the POSIX port ignores the stack buffer contents and sizes
 *     a pthread stack instead, real ports use the buffer directly)
 *   - configTOTAL_HEAP_SIZE (host value here is generous; size it to
 *     the target's RAM)
 *   - Interrupt priority settings (configKERNEL_INTERRUPT_PRIORITY etc.)
 *     are intentionally absent: the POSIX port does not use them, but
 *     most MCU ports require them.
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

/*-----------------------------------------------------------
 * Application specific definitions.
 *----------------------------------------------------------*/

/* Scheduler behaviour. */
#define configUSE_PREEMPTION                    1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 0
#define configUSE_TICKLESS_IDLE                 0
#define configUSE_TIME_SLICING                  1
#define configIDLE_SHOULD_YIELD                 1

/* Clock and tick. The POSIX port derives its tick from a host timer and
 * does not use configCPU_CLOCK_HZ to generate the tick; the value is
 * kept for compatibility with code that references it. */
#define configCPU_CLOCK_HZ                      ( ( unsigned long ) 100000000 )
#define configTICK_RATE_HZ                      ( ( TickType_t ) 1000 )
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS

/* Task sizing. Stack sizes are in StackType_t words. The POSIX port
 * needs larger stacks than a typical MCU port because tasks run as
 * pthreads and the example task calls printf(). */
#define configMAX_PRIORITIES                    ( 7 )
#define configMINIMAL_STACK_SIZE                ( ( configSTACK_DEPTH_TYPE ) 1024 )
#define configSTACK_DEPTH_TYPE                  uint32_t
#define configMAX_TASK_NAME_LEN                 ( 16 )

/* Number of cores. Guarded so the CMake FREERTOS_SMP_EXAMPLE option can
 * override it with -DconfigNUMBER_OF_CORES=2. */
#ifndef configNUMBER_OF_CORES
    #define configNUMBER_OF_CORES               1
#endif

/* Memory allocation: both static and dynamic allocation are enabled.
 * The application provides the idle and timer task memory itself
 * (see vApplicationGetIdleTaskMemory() / vApplicationGetTimerTaskMemory()
 * in main.c), so the kernel-provided static memory is disabled. */
#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        1
#define configKERNEL_PROVIDED_STATIC_MEMORY     0
#define configTOTAL_HEAP_SIZE                   ( ( size_t ) ( 128U * 1024U ) )
#define configUSE_MALLOC_FAILED_HOOK            0

/* Hooks and checking. Stack overflow checking method 2 fills the stack
 * with a known pattern and checks it on context switch; the hook in
 * main.c prints the offending task name and aborts. */
#define configCHECK_FOR_STACK_OVERFLOW          2
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_DAEMON_TASK_STARTUP_HOOK      0

/* Synchronisation primitives. The multi-task demo in main.c uses
 * all three families: a mutex (configUSE_MUTEXES) for the shared
 * statistics, a counting semaphore (configUSE_COUNTING_SEMAPHORES)
 * for free queue slots, and an event group (configUSE_EVENT_GROUPS,
 * below) for batch/done signalling. Recursive mutexes, queue sets
 * and task notifications stay enabled for extension but are not
 * used by the current demo. */
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_QUEUE_SETS                    1
#define configUSE_TASK_NOTIFICATIONS            1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1

/* Software timers. */
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               ( configMAX_PRIORITIES - 1 )
#define configTIMER_QUEUE_LENGTH                10
#define configTIMER_TASK_STACK_DEPTH            configMINIMAL_STACK_SIZE

/* Event groups (used by the demo's monitor task) and stream/message
 * buffers (compiled in, unused by the current demo but available
 * for extension). */
#define configUSE_EVENT_GROUPS                  1
#define configUSE_STREAM_BUFFERS                1

/* Co-routines are not used. */
#define configUSE_CO_ROUTINES                   0
#define configMAX_CO_ROUTINE_PRIORITIES         ( 2 )

/* Run-time statistics are off (enabling them on the POSIX port also
 * requires the portCONFIGURE_TIMER_FOR_RUN_TIME_STATS macros). */
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_TRACE_FACILITY                0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0

/* Miscellaneous. */
#define configUSE_APPLICATION_TASK_TAG          0
#define configUSE_NEWLIB_REENTRANT              0
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configNUM_THREAD_LOCAL_STORAGE_POINTERS 5

/* Trap errors during development. assert() prints the failed
 * expression and aborts on POSIX hosts; note it becomes a no-op in
 * NDEBUG (Release) builds. */
#define configASSERT( x )                       assert( x )

/*-----------------------------------------------------------
 * Optional API functions (INCLUDE_*) - only the functions the
 * application uses are compiled in.
 *----------------------------------------------------------*/
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskCleanUpResources           0
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_xTaskGetIdleTaskHandle          1
#define INCLUDE_eTaskGetState                   1
#define INCLUDE_xTaskResumeFromISR              1
#define INCLUDE_xQueueGetMutexHolder            1
#define INCLUDE_xSemaphoreGetMutexHolder        1
#define INCLUDE_xTimerPendFunctionCall          1
#define INCLUDE_xTaskAbortDelay                 0
#define INCLUDE_xTaskGetHandle                  0
#define INCLUDE_vTaskGetInfo                    0

#endif /* FREERTOS_CONFIG_H */
