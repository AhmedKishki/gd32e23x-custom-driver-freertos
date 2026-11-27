#pragma once

#define configCPU_CLOCK_HZ          72000000UL   /* equals CLOCK_SYSTEM_HZ in product.h */
#define configTICK_RATE_HZ          1000U
#define configUSE_PREEMPTION        1
#define configMAX_PRIORITIES        5
#define configMINIMAL_STACK_SIZE    128U         /* in words */
#define configTOTAL_HEAP_SIZE       2048U        /* in bytes */
#define configUSE_16_BIT_TICKS      0
#define configUSE_IDLE_HOOK         0
#define configUSE_TICK_HOOK         0

#define INCLUDE_vTaskDelay          1

#define configASSERT( x )                   \
    do {                                    \
        if( ( x ) == 0 ) {                  \
            taskDISABLE_INTERRUPTS();       \
            for( ;; ) { }                   \
        }                                   \
    } while( 0 )

/* Cortex-M23 port settings */
#define configENABLE_TRUSTZONE      0
#define configENABLE_FPU            0
#define configENABLE_MPU            0
