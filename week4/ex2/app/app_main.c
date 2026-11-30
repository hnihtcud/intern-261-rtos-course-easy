/* Week 4 / Ex2 -- data logger mini project, main implementation.
 * Native FreeRTOS API only.
 */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "main.h"
#include "params.h"
#include "mpu6050.h"
#include "sampler_isr.h"
#include "logger_task.h"
#include "datalogger_types.h"
#include "measure_task.h"
extern TIM_HandleTypeDef htim2;
static QueueHandle_t log_q;
static volatile uint32_t drop_log = 0U;

static int16_t average_axis(int16_t current, int16_t previous){
    return (int16_t)(((int32_t)current + (int32_t)previous) / 2);
}

static void process_task(void *argument)
{
    (void)argument;
    sensor_sample_t sample;
    __HAL_TIM_CLEAR_FLAG(&htim2, TIM_FLAG_UPDATE);
    HAL_StatusTypeDef status = HAL_TIM_Base_Start_IT(&htim2);
    configASSERT(status == HAL_OK);

    sensor_sample_t previous_raw = {0};
    BaseType_t has_previous = pdFALSE;

    for (;;) {
        if (xQueueReceive(sample_queue, &sample, portMAX_DELAY) != pdPASS) {
            continue;
        }

        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, GPIO_PIN_SET);

        sensor_sample_t filtered = sample;

        if (has_previous == pdTRUE) {
            filtered.accel_x = average_axis(sample.accel_x, previous_raw.accel_x);
            filtered.accel_y = average_axis(sample.accel_y, previous_raw.accel_y);
            filtered.accel_z = average_axis(sample.accel_z, previous_raw.accel_z);

            filtered.gyro_x = average_axis(sample.gyro_x, previous_raw.gyro_x);
            filtered.gyro_y = average_axis(sample.gyro_y, previous_raw.gyro_y);
            filtered.gyro_z = average_axis(sample.gyro_z, previous_raw.gyro_z);
        }

        previous_raw = sample;
        has_previous = pdTRUE;

        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_7, GPIO_PIN_RESET);

        if (xQueueSend(log_q, &filtered, 0U) != pdPASS) {
            drop_log++;
        }
    }
}

void app_main(void)
{
    mpu6050_init();
    sampler_isr_init();

    log_q = xQueueCreate(32U, sizeof(sensor_sample_t));
    configASSERT(log_q != NULL);

    uart_tx_mutex = xSemaphoreCreateMutex();
    configASSERT(uart_tx_mutex != NULL);

    /* TODO: xTaskCreate(logger_task, ...) at the priority you justified in
     *       week4/ex1/REPORT.md section 1. Do not pick priorities
     *       differently here without updating the design doc. */

    BaseType_t result = xTaskCreate(logger_task, "logger", 256U, log_q, 2U, NULL);
    configASSERT(result == pdPASS);

    result = xTaskCreate(process_task, "process", 128U, NULL, 3U, NULL);
    configASSERT(result == pdPASS);

    result = xTaskCreate(measure_task, "measure", 512U, NULL, 1U, NULL);
    configASSERT(result == pdPASS);

    result = xTaskCreate(noise_task, "noise", 128U, NULL, 4U, NULL);
    configASSERT(result == pdPASS);

    vTaskStartScheduler();

    for (;;) {
    }
}