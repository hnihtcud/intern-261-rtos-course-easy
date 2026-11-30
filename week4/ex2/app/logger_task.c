/* Week 4 / Ex2 -- batches samples from sample_queue and writes them to
 * UART in blocks of LOG_BLOCK_SAMPLES.
 * Native FreeRTOS API only.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "main.h"
#include "params.h"
#include "datalogger_types.h"
#include "sampler_isr.h"
#include "logger_task.h"
#include "measure_task.h"
extern UART_HandleTypeDef huart1;

static sensor_sample_t block[LOG_BLOCK_SAMPLES];
volatile UBaseType_t logger_queue_max_observed = 0U;
volatile uint32_t logger_tx_errors = 0U;

void logger_task(void *argument)
{
    QueueHandle_t log_q = (QueueHandle_t)argument;
    uint32_t filled = 0U;

    configASSERT(log_q != NULL);
    configASSERT(uart_tx_mutex != NULL);
    for (;;) {
        /* TODO 1: xQueueReceive(sample_queue, &block[filled], portMAX_DELAY).
         *
         * TODO 2: once filled == LOG_BLOCK_SAMPLES, HAL_UART_Transmit (or
         *         _DMA) the whole block out over USART1 at UART_BAUD, then
         *         reset filled = 0. Pick a wire format (binary struct dump
         *         or text) and document it in REPORT.md so your own
         *         decoding script in ex3 can parse it.
         *
         * TODO 3: if you need to know whether the queue is backing up
         *         (ex1 REPORT.md section 5), check uxQueueMessagesWaiting()
         *         here and report the high-water mark in week4/ex3. */
        UBaseType_t waiting = uxQueueMessagesWaiting(log_q);
        if (waiting > logger_queue_max_observed) {
            logger_queue_max_observed = waiting;
        }

        if (xQueueReceive(log_q, &block[filled], portMAX_DELAY) != pdPASS) {
            continue;
        }

        filled++;
        if (filled == LOG_BLOCK_SAMPLES) {
            if (xSemaphoreTake(uart_tx_mutex, portMAX_DELAY) != pdTRUE) {
                logger_tx_errors++;
                filled = 0U;
                continue;
            }

            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
            HAL_StatusTypeDef status = HAL_UART_Transmit(
                &huart1, (uint8_t *)block, (uint16_t)sizeof(block), 100U);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);

            xSemaphoreGive(uart_tx_mutex);

            if (status != HAL_OK) {
                logger_tx_errors++;
            }

            filled = 0U;
        }
    }
}