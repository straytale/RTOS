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
 * This is a simple main that will start the FreeRTOS-Kernel and run a periodic task
 * that only delays if compiled with the template port, this project will do nothing.
 * For more information on getting started please look here:
 * https://www.freertos.org/Documentation/01-FreeRTOS-quick-start/01-Beginners-guide/02-Quick-start-guide
 *
 * Modified by straytale (2026) from the FreeRTOS template example:
 *   - check the xTaskCreateStatic() return value instead of discarding it
 *   - report and exit if vTaskStartScheduler() ever returns
 *   - use pdMS_TO_TICKS() with a named period constant
 *   - give the example task a larger stack (it calls printf())
 *   - make the stack overflow hook print the task name and abort
 *   - provide the idle/timer task static memory required when
 *     configSUPPORT_STATIC_ALLOCATION is 1
 *   - remove unused includes (queue.h, timers.h, semphr.h)
 */

/* FreeRTOS includes. */
#include <FreeRTOS.h>
#include <task.h>

/* Standard includes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/*-----------------------------------------------------------*/

/* Period of the example task, in milliseconds. */
#define EXAMPLE_TASK_PERIOD_MS    ( 100U )

/* The example task calls printf(), which needs considerably more stack
 * than configMINIMAL_STACK_SIZE on most ports, so it gets 4x the
 * minimal stack. Verify with uxTaskGetStackHighWaterMark() when
 * retargeting. */
#define EXAMPLE_TASK_STACK_WORDS  ( configMINIMAL_STACK_SIZE * 4U )

#define EXAMPLE_TASK_PRIORITY     ( configMAX_PRIORITIES - 1U )

/*-----------------------------------------------------------*/

static void exampleTask( void * parameters ) __attribute__( ( noreturn ) );

/*-----------------------------------------------------------*/

static void exampleTask( void * parameters )
{
    /* Unused parameters. */
    ( void ) parameters;

    for( ; ; )
    {
        ( void ) printf( "Example FreeRTOS Task\n" );
        ( void ) fflush( stdout );

        /* Example Task Code */
        vTaskDelay( pdMS_TO_TICKS( EXAMPLE_TASK_PERIOD_MS ) );
    }
}
/*-----------------------------------------------------------*/

int main( void )
{
    static StaticTask_t exampleTaskTCB;
    static StackType_t exampleTaskStack[ EXAMPLE_TASK_STACK_WORDS ];
    TaskHandle_t exampleTaskHandle;

    ( void ) printf( "Example FreeRTOS Project\n" );
    ( void ) fflush( stdout );

    exampleTaskHandle = xTaskCreateStatic( &exampleTask,
                                           "example",
                                           EXAMPLE_TASK_STACK_WORDS,
                                           NULL,
                                           EXAMPLE_TASK_PRIORITY,
                                           &( exampleTaskStack[ 0 ] ),
                                           &( exampleTaskTCB ) );

    if( exampleTaskHandle == NULL )
    {
        ( void ) fprintf( stderr, "Failed to create the example task\n" );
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
