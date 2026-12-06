#pragma once
// FreeRTOS as the compiler sees it inside a SolarOS module: one task, the
// worker livescript runs on. Creating a task fails (the shader translator
// and executeAsTask() then work on the calling task), and the semaphores and
// critical sections, which only guard against other tasks of the compiler,
// have nothing to wait for.
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int32_t BaseType_t;
typedef uint32_t UBaseType_t;
typedef uint32_t TickType_t;
typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
typedef struct { int unused; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
#define pdFALSE ((BaseType_t)0)
#define pdTRUE ((BaseType_t)1)
#define pdPASS pdTRUE
#define pdFAIL pdFALSE
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define tskNO_AFFINITY ((BaseType_t)0x7FFFFFFF)
#define configNUMBER_OF_CORES 2
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
BaseType_t xPortGetCoreID(void);
#ifdef __cplusplus
}
#endif
