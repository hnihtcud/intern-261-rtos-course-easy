/* Week 4 / Ex2 -- MPU6050 over I2C1.
 * Native FreeRTOS API only.
 */
#include "main.h"
#include "mpu6050.h"
#include "sampler_isr.h"

#define MPU6050_ADDR        (0x68 << 1)
#define REG_PWR_MGMT_1       0x6B
#define REG_ACCEL_XOUT_H     0x3B

extern I2C_HandleTypeDef hi2c1;

static uint8_t s_rx_buf[14];
static uint8_t s_initialized;
static sensor_sample_t *volatile s_pending_sample;

volatile uint32_t mpu6050_i2c_errors = 0U;
volatile uint32_t mpu6050_busy_drops = 0U;

static int16_t read_i16_be(const uint8_t *bytes)
{
    uint16_t value = ((uint16_t)bytes[0] << 8) | bytes[1];
    return (int16_t)value;
}

void mpu6050_init(void)
{
    /* TODO 1: HAL_I2C_Mem_Write(&hi2c1, MPU6050_ADDR, REG_PWR_MGMT_1, 1,
     *         &(uint8_t){0}, 1, 100) -- wake the sensor up out of sleep. */
    uint8_t power_config = 0U;

    s_initialized = 0U;
    if (HAL_I2C_Mem_Write(&hi2c1,
                          MPU6050_ADDR,
                          REG_PWR_MGMT_1,
                          I2C_MEMADD_SIZE_8BIT,
                          &power_config,
                          1U,
                          100U) != HAL_OK) {
        mpu6050_i2c_errors++;
        return;
    }

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    s_initialized = 1U;
}

void mpu6050_read_sample(sensor_sample_t *out)
{
    /* TODO 2: HAL_I2C_Mem_Read(&hi2c1, MPU6050_ADDR, REG_ACCEL_XOUT_H, 1,
     *         buf, 14, 100) -- 14 bytes: accel x/y/z, temp, gyro x/y/z,
     *         big-endian. Fill out->timestamp with the DWT cycle counter
     *         (reuse runtime_stats_timer_value() style from week3/ex4) and
     *         the fields you added to sensor_sample_t in week4/ex1. */
    if (out == NULL || s_initialized == 0U) {
        return;
    }

    if (s_pending_sample != NULL ||
        HAL_I2C_GetState(&hi2c1) != HAL_I2C_STATE_READY ||
        __HAL_I2C_GET_FLAG(&hi2c1, I2C_FLAG_BUSY) != RESET) {
        mpu6050_busy_drops++;
        return;
    }

    s_pending_sample = out;

    HAL_StatusTypeDef status = HAL_I2C_Mem_Read_IT(
        &hi2c1,
        MPU6050_ADDR,
        REG_ACCEL_XOUT_H,
        I2C_MEMADD_SIZE_8BIT,
        s_rx_buf,
        sizeof(s_rx_buf)
    );

    if (status != HAL_OK) {
        s_pending_sample = NULL;

        if (status == HAL_BUSY) {
            mpu6050_busy_drops++;
        } else {
            mpu6050_i2c_errors++;
        }
    }
}

void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c != &hi2c1 || s_pending_sample == NULL) {
        return;
    }

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_SET);

    sensor_sample_t *sample = s_pending_sample;

    sample->timestamp = DWT->CYCCNT;
    sample->accel_x = read_i16_be(&s_rx_buf[0]);
    sample->accel_y = read_i16_be(&s_rx_buf[2]);
    sample->accel_z = read_i16_be(&s_rx_buf[4]);
    sample->gyro_x  = read_i16_be(&s_rx_buf[8]);
    sample->gyro_y  = read_i16_be(&s_rx_buf[10]);
    sample->gyro_z  = read_i16_be(&s_rx_buf[12]);

    sampler_sample_ready_from_isr(sample);
    s_pending_sample = NULL;

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_6, GPIO_PIN_RESET);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c == &hi2c1 && s_pending_sample != NULL) {
        s_pending_sample = NULL;
        mpu6050_i2c_errors++;
    }
}