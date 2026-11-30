/* Week 4 / Ex3 -- CPU%/stack HWM measurement + worst-case load generator.
 * Native FreeRTOS API only.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include "main.h"
#include "params.h"
#include "measure_task.h"

#ifndef STATS_WINDOW_MS
#define STATS_WINDOW_MS 1000U
#endif

#define MAX_MEASURED_TASKS  8U
#define NOISE_BUSY_US      3000U
#define NOISE_PERIOD_MS     10U

extern UART_HandleTypeDef huart1;

SemaphoreHandle_t uart_tx_mutex;

static void uart_print(const char *text)
{
    size_t length = strlen(text);

    if (length > 0U) {
        (void)HAL_UART_Transmit(
            &huart1, (uint8_t *)text, (uint16_t)length, 200U
        );
    }
}

void measure_timer_init(void)
{
    /* TODO 1: identical DWT enable sequence as week3/ex4
     *         runtime_stats_timer_init() -- if that task already exists in
     *         this project, call it directly instead of duplicating. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    /* MPU6050 timestamps may already be using this counter. */
    if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U) {
        DWT->CYCCNT = 0U;
        DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    }
}

uint32_t measure_timer_value(void)
{
    /* TODO 2: return DWT->CYCCNT, same as week3/ex4. */
    return DWT->CYCCNT;
}

void measure_task(void *argument)
{
    (void)argument;

    static char buf[512];
    static TaskStatus_t tasks[MAX_MEASURED_TASKS];

    const TickType_t period = pdMS_TO_TICKS(STATS_WINDOW_MS);
    TickType_t last_wake = xTaskGetTickCount();

    configASSERT(period > 0U);
    configASSERT(uart_tx_mutex != NULL);

    for (;;) {
        vTaskDelayUntil(&last_wake, period);

        /* TODO 3: vTaskGetRunTimeStats(buf) -> print over UART.
         *
         * TODO 4: for every task handle you created in week4/ex2/app_main.c,
         *         print uxTaskGetStackHighWaterMark(handle) * sizeof(StackType_t)
         *         in bytes -- that is the margin left, not the stack used. */
        UBaseType_t count = uxTaskGetSystemState(tasks, MAX_MEASURED_TASKS, NULL);
        if (count == 0U) {
            continue;
        }

        buf[0] = '\0';
        vTaskGetRunTimeStats(buf);

        if (xSemaphoreTake(uart_tx_mutex, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        uart_print("\r\nTask\tRuntime\tCPU%\r\n");
        uart_print(buf);
        uart_print("\r\nTask\tStack HWM (bytes)\r\n");

        for (UBaseType_t i = 0U; i < count; i++) {
            unsigned long hwm_bytes =
                (unsigned long)uxTaskGetStackHighWaterMark(tasks[i].xHandle)
                * sizeof(StackType_t);

            int length = snprintf(
                buf, sizeof(buf), "%s\t%lu\r\n",
                tasks[i].pcTaskName, hwm_bytes
            );

            if (length > 0 && (size_t)length < sizeof(buf)) {
                uart_print(buf);
            }
        }

        xSemaphoreGive(uart_tx_mutex);
    }
}

void noise_task(void *argument)
{
    (void)argument;

    const TickType_t period = pdMS_TO_TICKS(NOISE_PERIOD_MS);
    const uint32_t busy_cycles = (uint32_t)(
        ((uint64_t)SystemCoreClock * NOISE_BUSY_US) / 1000000U
    );
    TickType_t last_wake = xTaskGetTickCount();

    configASSERT(period > 0U);
    configASSERT(busy_cycles > 0U);

    for (;;) {
        /* TODO 5: tight busy-loop (no vTaskDelay) sized to steal enough CPU
         *         that logger_task gets measurably delayed -- this is what
         *         makes the latency measurement in README step 3 an actual
         *         worst-case instead of an idle-system number. Document the
         *         loop size/duration you picked in REPORT.md. */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);

        const uint32_t start = measure_timer_value();

        while ((uint32_t)(measure_timer_value() - start) < busy_cycles) {
            __NOP();
        }

        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);

        vTaskDelayUntil(&last_wake, period);
    }
}