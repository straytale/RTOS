/*
 * FreeRTOS Kernel <DEVELOPMENT BRANCH>
 * Copyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * https://www.FreeRTOS.org
 * https://github.com/FreeRTOS
 *
 */

/*
 * Multi-task demonstration built on the FreeRTOS template example.
 *
 * Three application tasks cooperate through four synchronisation
 * mechanisms, each used for the job it is designed for:
 *
 *   - Queue (producer -> consumer): transfers data by value and
 *     blocks the receiver while empty. This is the data path.
 *   - Counting semaphore (free slots): counts how many queue slots
 *     are still free. A semaphore has no owner and no priority
 *     inheritance; it only counts/signals. The queue would block on
 *     its own when full, but the explicit slot count mirrors the
 *     classic bounded-buffer pattern and makes the accounting
 *     visible for teaching purposes.
 *   - Mutex (shared statistics): protects the statistics struct
 *     that several tasks read and write. Unlike a semaphore, a
 *     mutex has an owner (only the holder may give it back) and
 *     supports priority inheritance, which bounds priority
 *     inversion. Use a mutex for mutual exclusion, a semaphore
 *     for signalling/counting.
 *   - Event group (batch / done bits): lets the monitor task wait
 *     for named conditions ("a batch of 5 is ready", "all items
 *     are done") instead of polling shared variables.
 *
 * The demo is finite and self-verifying so it can run as a CI smoke
 * test: the producer sends DEMO_TOTAL_ITEMS readings, the consumer
 * checks their order and accumulates a checksum, and the monitor
 * verifies produced == consumed, the expected checksum and zero
 * errors before printing "DEMO COMPLETE ..." and exiting the
 * process with EXIT_SUCCESS. Any mismatch (or a timeout waiting
 * for completion) prints "DEMO FAILED ..." and exits with
 * EXIT_FAILURE.
 *
 * On the POSIX port each task runs on a pthread, so exit() called
 * from the monitor task terminates the whole process; this is how
 * the demo ends even though vTaskStartScheduler() never returns.
 * On a bare-metal port there is no process to exit: the monitor
 * would instead stop the other tasks and signal completion in a
 * port-specific way (for example by suspending itself and letting
 * a test harness inspect the statistics).
 *
 * Robustness kept from the template-based version:
 *   - every object creation (tasks, queue, mutex, semaphore, event
 *     group) is checked for failure before the scheduler starts
 *   - a message is reported and EXIT_FAILURE returned if
 *     vTaskStartScheduler() ever returns
 *   - pdMS_TO_TICKS() is used with named period constants
 *   - tasks that call printf() get a larger stack
 *   - the stack overflow hook prints the task name and aborts
 *   - the idle/timer task static memory required when
 *     configSUPPORT_STATIC_ALLOCATION is 1 is provided
 */

/* FreeRTOS includes. */
#include <FreeRTOS.h>
#include <event_groups.h>
#include <queue.h>
#include <semphr.h>
#include <task.h>

/* Standard includes. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/*-----------------------------------------------------------*/

/* Demo shape: the producer sends this many readings, one every
 * PRODUCER_PERIOD_MS, and the monitor reports statistics after
 * every BATCH_SIZE consumed readings. The expected checksum is
 * derived from readingValue() below, so the demo verifies itself
 * instead of trusting a magic constant. */
#define DEMO_TOTAL_ITEMS          ( 20U )
#define PRODUCER_PERIOD_MS        ( 50U )
#define BATCH_SIZE                ( 5U )
#define READING_QUEUE_LENGTH      ( 5U )

/* How long the monitor waits for the next batch/done event before
 * declaring the demo stuck. The whole demo takes about
 * DEMO_TOTAL_ITEMS * PRODUCER_PERIOD_MS = 1 s, so 5 s per wait is
 * generous headroom for a loaded CI machine. */
#define MONITOR_WAIT_TIMEOUT_MS   ( 5000U )
#define MONITOR_MAX_TIMEOUTS      ( 2U )

/* The tasks call printf(), which needs considerably more stack
 * than configMINIMAL_STACK_SIZE on most ports, so they get 4x the
 * minimal stack. Verify with uxTaskGetStackHighWaterMark() when
 * retargeting. */
#define DEMO_TASK_STACK_WORDS     ( configMINIMAL_STACK_SIZE * 4U )

/* Priorities (configMAX_PRIORITIES is 7, so 0..6 are usable and 6
 * is reserved for the timer task). The consumer outranks the
 * producer so queued readings are drained promptly; the monitor
 * is lowest because it only reports. */
#define CONSUMER_PRIORITY         ( 3U )
#define PRODUCER_PRIORITY         ( 2U )
#define MONITOR_PRIORITY          ( 1U )

/* Event group bits. */
#define EVENT_BIT_BATCH_READY     ( ( EventBits_t ) 0x01U )
#define EVENT_BIT_ALL_DONE        ( ( EventBits_t ) 0x02U )

/*-----------------------------------------------------------*/

/* One reading produced by the producer task. Sent through the
 * queue by value (the queue copies the struct). */
typedef struct
{
    uint32_t sequence;   /* 0, 1, 2, ... DEMO_TOTAL_ITEMS - 1. */
    uint32_t value;      /* Deterministic payload, see readingValue(). */
    TickType_t tick;     /* xTaskGetTickCount() when produced. */
} Reading_t;

/* Statistics shared between tasks. Every access is serialised by
 * statsMutex; the struct itself is plain data. */
typedef struct
{
    uint32_t produced;      /* Readings successfully queued. */
    uint32_t consumed;      /* Readings processed by the consumer. */
    uint32_t checksum;      /* Sum of consumed values. */
    uint32_t orderErrors;   /* Readings received out of sequence. */
    uint32_t sendFailures;  /* Producer sends that failed. */
} DemoStats_t;

/*-----------------------------------------------------------*/

static QueueHandle_t readingQueue;
static SemaphoreHandle_t freeSlotsSemaphore;
static SemaphoreHandle_t statsMutex;
static EventGroupHandle_t demoEvents;
static DemoStats_t stats;

/*-----------------------------------------------------------*/

static void producerTask( void * parameters );
static void consumerTask( void * parameters );
static void monitorTask( void * parameters );

/* Deterministic payload for a sequence number. Producer and
 * monitor share this function, so the expected checksum is
 * computed, not hard-coded. */
static uint32_t readingValue( uint32_t sequence )
{
    return ( sequence * 37U ) + 11U;
}

static uint32_t expectedChecksum( void )
{
    uint32_t sum = 0U;
    uint32_t sequence;

    for( sequence = 0U; sequence < DEMO_TOTAL_ITEMS; sequence++ )
    {
        sum += readingValue( sequence );
    }

    return sum;
}

/* Copy the shared statistics under the mutex. The mutex is held
 * only for the copy, never across printf(), so reporting cannot
 * block the producer/consumer for the duration of I/O. */
static DemoStats_t snapshotStats( void )
{
    DemoStats_t copy;

    ( void ) xSemaphoreTake( statsMutex, portMAX_DELAY );
    copy = stats;
    ( void ) xSemaphoreGive( statsMutex );

    return copy;
}

/*-----------------------------------------------------------*/

static void producerTask( void * parameters )
{
    uint32_t sequence;
    TickType_t lastWakeTime;

    ( void ) parameters;

    lastWakeTime = xTaskGetTickCount();

    for( sequence = 0U; sequence < DEMO_TOTAL_ITEMS; sequence++ )
    {
        Reading_t reading;

        /* Bounded-buffer accounting: claim a free slot before
         * queueing. The semaphore starts with READING_QUEUE_LENGTH
         * tokens, so this only blocks while the queue is full. */
        if( xSemaphoreTake( freeSlotsSemaphore,
                            pdMS_TO_TICKS( MONITOR_WAIT_TIMEOUT_MS ) ) != pdTRUE )
        {
            ( void ) xSemaphoreTake( statsMutex, portMAX_DELAY );
            stats.sendFailures++;
            ( void ) xSemaphoreGive( statsMutex );
            ( void ) printf( "[producer] no free slot for seq=%" PRIu32 "\n",
                             sequence );
            ( void ) fflush( stdout );
            continue;
        }

        reading.sequence = sequence;
        reading.value = readingValue( sequence );
        reading.tick = xTaskGetTickCount();

        /* A slot was claimed, so the queue has room and a zero
         * timeout send must succeed; treat anything else as a
         * demo failure and hand the slot back. */
        if( xQueueSend( readingQueue, &reading, 0U ) != pdTRUE )
        {
            ( void ) xSemaphoreGive( freeSlotsSemaphore );
            ( void ) xSemaphoreTake( statsMutex, portMAX_DELAY );
            stats.sendFailures++;
            ( void ) xSemaphoreGive( statsMutex );
            ( void ) printf( "[producer] queue send failed seq=%" PRIu32 "\n",
                             sequence );
            ( void ) fflush( stdout );
            continue;
        }

        ( void ) xSemaphoreTake( statsMutex, portMAX_DELAY );
        stats.produced++;
        ( void ) xSemaphoreGive( statsMutex );

        ( void ) printf( "[producer] sent seq=%" PRIu32 " value=%" PRIu32
                         " tick=%lu\n",
                         reading.sequence,
                         reading.value,
                         ( unsigned long ) reading.tick );
        ( void ) fflush( stdout );

        /* Fixed-period production: vTaskDelayUntil() keeps the
         * period stable instead of drifting by the work time.
         * No delay after the last reading, so this task can
         * report completion and delete itself promptly. */
        if( sequence + 1U < DEMO_TOTAL_ITEMS )
        {
            vTaskDelayUntil( &lastWakeTime,
                             pdMS_TO_TICKS( PRODUCER_PERIOD_MS ) );
        }
    }

    ( void ) printf( "[producer] all %" PRIu32 " readings sent\n",
                     ( uint32_t ) DEMO_TOTAL_ITEMS );
    ( void ) fflush( stdout );

    /* Nothing left to do: delete this task. The consumer and
     * monitor finish the demo. */
    vTaskDelete( NULL );
}
/*-----------------------------------------------------------*/

static void consumerTask( void * parameters )
{
    uint32_t expectedSequence = 0U;

    ( void ) parameters;

    for( ; ; )
    {
        Reading_t reading;
        DemoStats_t after;
        EventBits_t bitsToSet = ( EventBits_t ) 0U;

        /* Block until a reading arrives; the queue is the
         * synchronisation for the data path. */
        if( xQueueReceive( readingQueue, &reading, portMAX_DELAY ) != pdTRUE )
        {
            continue;
        }

        /* The reading left the queue, so its slot is free again. */
        ( void ) xSemaphoreGive( freeSlotsSemaphore );

        ( void ) xSemaphoreTake( statsMutex, portMAX_DELAY );
        if( reading.sequence != expectedSequence )
        {
            stats.orderErrors++;
        }
        stats.consumed++;
        stats.checksum += reading.value;
        after = stats;
        ( void ) xSemaphoreGive( statsMutex );

        expectedSequence++;

        ( void ) printf( "[consumer] processed seq=%" PRIu32
                         " value=%" PRIu32 " checksum=%" PRIu32 "\n",
                         reading.sequence,
                         reading.value,
                         after.checksum );
        ( void ) fflush( stdout );

        if( ( after.consumed % BATCH_SIZE ) == 0U )
        {
            bitsToSet |= EVENT_BIT_BATCH_READY;
        }
        if( after.consumed >= DEMO_TOTAL_ITEMS )
        {
            bitsToSet |= EVENT_BIT_ALL_DONE;
        }
        if( bitsToSet != ( EventBits_t ) 0U )
        {
            ( void ) xEventGroupSetBits( demoEvents, bitsToSet );
        }

        if( after.consumed >= DEMO_TOTAL_ITEMS )
        {
            ( void ) printf( "[consumer] all readings processed\n" );
            ( void ) fflush( stdout );
            vTaskDelete( NULL );
        }
    }
}
/*-----------------------------------------------------------*/

static void monitorTask( void * parameters )
{
    uint32_t timeouts = 0U;

    ( void ) parameters;

    for( ; ; )
    {
        EventBits_t bits;
        DemoStats_t snapshot;

        /* Wait for either condition, clearing the bits on exit so
         * each batch is reported once. The timeout turns a stuck
         * demo into a failure instead of an infinite hang. */
        bits = xEventGroupWaitBits( demoEvents,
                                    EVENT_BIT_BATCH_READY | EVENT_BIT_ALL_DONE,
                                    pdTRUE,   /* Clear bits on exit. */
                                    pdFALSE,  /* Wait for any bit. */
                                    pdMS_TO_TICKS( MONITOR_WAIT_TIMEOUT_MS ) );

        if( bits == ( EventBits_t ) 0U )
        {
            timeouts++;
            ( void ) printf( "[monitor] waiting... (timeout %" PRIu32
                             " of %" PRIu32 ")\n",
                             timeouts,
                             ( uint32_t ) MONITOR_MAX_TIMEOUTS );
            ( void ) fflush( stdout );

            if( timeouts >= MONITOR_MAX_TIMEOUTS )
            {
                snapshot = snapshotStats();
                ( void ) printf( "DEMO FAILED reason=timeout produced=%" PRIu32
                                 " consumed=%" PRIu32 "\n",
                                 snapshot.produced,
                                 snapshot.consumed );
                ( void ) fflush( stdout );
                exit( EXIT_FAILURE );
            }
            continue;
        }

        snapshot = snapshotStats();

        if( ( bits & EVENT_BIT_BATCH_READY ) != ( EventBits_t ) 0U )
        {
            ( void ) printf( "[monitor] batch: produced=%" PRIu32
                             " consumed=%" PRIu32 " checksum=%" PRIu32 "\n",
                             snapshot.produced,
                             snapshot.consumed,
                             snapshot.checksum );
            ( void ) fflush( stdout );
        }

        if( ( bits & EVENT_BIT_ALL_DONE ) != ( EventBits_t ) 0U )
        {
            uint32_t expected = expectedChecksum();

            if( ( snapshot.produced == DEMO_TOTAL_ITEMS ) &&
                ( snapshot.consumed == DEMO_TOTAL_ITEMS ) &&
                ( snapshot.checksum == expected ) &&
                ( snapshot.orderErrors == 0U ) &&
                ( snapshot.sendFailures == 0U ) )
            {
                ( void ) printf( "DEMO COMPLETE produced=%" PRIu32
                                 " consumed=%" PRIu32 " checksum=%" PRIu32
                                 " expected_checksum=%" PRIu32
                                 " order_errors=%" PRIu32
                                 " send_failures=%" PRIu32 "\n",
                                 snapshot.produced,
                                 snapshot.consumed,
                                 snapshot.checksum,
                                 expected,
                                 snapshot.orderErrors,
                                 snapshot.sendFailures );
                ( void ) fflush( stdout );
                exit( EXIT_SUCCESS );
            }

            ( void ) printf( "DEMO FAILED produced=%" PRIu32
                             " consumed=%" PRIu32 " checksum=%" PRIu32
                             " expected_checksum=%" PRIu32
                             " order_errors=%" PRIu32
                             " send_failures=%" PRIu32 "\n",
                             snapshot.produced,
                             snapshot.consumed,
                             snapshot.checksum,
                             expected,
                             snapshot.orderErrors,
                             snapshot.sendFailures );
            ( void ) fflush( stdout );
            exit( EXIT_FAILURE );
        }
    }
}
/*-----------------------------------------------------------*/

int main( void )
{
    /* Static storage for every kernel object: this demo creates
     * nothing from the heap, so creation can only fail if a
     * parameter is invalid, and every result is still checked. */
    static StaticQueue_t queueBuffer;
    static uint8_t queueStorage[ READING_QUEUE_LENGTH * sizeof( Reading_t ) ];
    static StaticSemaphore_t freeSlotsBuffer;
    static StaticSemaphore_t statsMutexBuffer;
    static StaticEventGroup_t eventsBuffer;

    static StaticTask_t producerTCB;
    static StackType_t producerStack[ DEMO_TASK_STACK_WORDS ];
    static StaticTask_t consumerTCB;
    static StackType_t consumerStack[ DEMO_TASK_STACK_WORDS ];
    static StaticTask_t monitorTCB;
    static StackType_t monitorStack[ DEMO_TASK_STACK_WORDS ];

    TaskHandle_t producerHandle;
    TaskHandle_t consumerHandle;
    TaskHandle_t monitorHandle;

    ( void ) printf( "RTOS multi-task demo: producer/consumer with queue, "
                     "counting semaphore, mutex and event group\n" );
    ( void ) fflush( stdout );

    readingQueue = xQueueCreateStatic( READING_QUEUE_LENGTH,
                                       ( UBaseType_t ) sizeof( Reading_t ),
                                       queueStorage,
                                       &queueBuffer );
    freeSlotsSemaphore = xSemaphoreCreateCountingStatic( READING_QUEUE_LENGTH,
                                                         READING_QUEUE_LENGTH,
                                                         &freeSlotsBuffer );
    statsMutex = xSemaphoreCreateMutexStatic( &statsMutexBuffer );
    demoEvents = xEventGroupCreateStatic( &eventsBuffer );

    if( ( readingQueue == NULL ) || ( freeSlotsSemaphore == NULL ) ||
        ( statsMutex == NULL ) || ( demoEvents == NULL ) )
    {
        ( void ) fprintf( stderr,
                          "Failed to create a synchronisation object\n" );
        return EXIT_FAILURE;
    }

    producerHandle = xTaskCreateStatic( &producerTask,
                                        "producer",
                                        DEMO_TASK_STACK_WORDS,
                                        NULL,
                                        PRODUCER_PRIORITY,
                                        &( producerStack[ 0 ] ),
                                        &( producerTCB ) );
    consumerHandle = xTaskCreateStatic( &consumerTask,
                                        "consumer",
                                        DEMO_TASK_STACK_WORDS,
                                        NULL,
                                        CONSUMER_PRIORITY,
                                        &( consumerStack[ 0 ] ),
                                        &( consumerTCB ) );
    monitorHandle = xTaskCreateStatic( &monitorTask,
                                       "monitor",
                                       DEMO_TASK_STACK_WORDS,
                                       NULL,
                                       MONITOR_PRIORITY,
                                       &( monitorStack[ 0 ] ),
                                       &( monitorTCB ) );

    if( ( producerHandle == NULL ) || ( consumerHandle == NULL ) ||
        ( monitorHandle == NULL ) )
    {
        ( void ) fprintf( stderr, "Failed to create a demo task\n" );
        return EXIT_FAILURE;
    }

    /* Start the scheduler. */
    vTaskStartScheduler();

    /* vTaskStartScheduler() only returns if there was not enough heap
     * memory available to create the idle (or timer) task. */
    ( void ) fprintf( stderr,
                      "vTaskStartScheduler() returned: insufficient heap memory\n" );

    return EXIT_FAILURE;
}
/*-----------------------------------------------------------*/

#if ( configSUPPORT_STATIC_ALLOCATION == 1 )

    /* configSUPPORT_STATIC_ALLOCATION is 1, so the application must
     * provide the memory used by the idle task. */
    void vApplicationGetIdleTaskMemory( StaticTask_t ** ppxIdleTaskTCBBuffer,
                                        StackType_t ** ppxIdleTaskStackBuffer,
                                        configSTACK_DEPTH_TYPE * pulIdleTaskStackSize )
    {
        static StaticTask_t xIdleTaskTCB;
        static StackType_t uxIdleTaskStack[ configMINIMAL_STACK_SIZE ];

        *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;
        *ppxIdleTaskStackBuffer = uxIdleTaskStack;
        *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
    }

    #if ( configUSE_TIMERS == 1 )

        /* configUSE_TIMERS is 1 and static allocation is enabled, so
         * the application must also provide the timer task memory. */
        void vApplicationGetTimerTaskMemory( StaticTask_t ** ppxTimerTaskTCBBuffer,
                                             StackType_t ** ppxTimerTaskStackBuffer,
                                             configSTACK_DEPTH_TYPE * pulTimerTaskStackSize )
        {
            static StaticTask_t xTimerTaskTCB;
            static StackType_t uxTimerTaskStack[ configTIMER_TASK_STACK_DEPTH ];

            *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;
            *ppxTimerTaskStackBuffer = uxTimerTaskStack;
            *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
        }

    #endif /* configUSE_TIMERS */

#endif /* configSUPPORT_STATIC_ALLOCATION */
/*-----------------------------------------------------------*/

#if ( configCHECK_FOR_STACK_OVERFLOW > 0 )

    void vApplicationStackOverflowHook( TaskHandle_t xTask,
                                        char * pcTaskName )
    {
        /* A stack overflow is a fatal error: say which task overflowed
         * (pcTaskName may itself be corrupted if the overflow overwrote
         * the TCB, in which case inspect pxCurrentTCB in a debugger)
         * and stop the program instead of failing silently. */
        ( void ) xTask;
        ( void ) fprintf( stderr,
                          "Stack overflow in task: %s\n",
                          ( pcTaskName != NULL ) ? pcTaskName : "<unknown>" );
        abort();
    }

#endif /* #if ( configCHECK_FOR_STACK_OVERFLOW > 0 ) */
/*-----------------------------------------------------------*/
