#ifndef SAMPLER_ISR_H
#define SAMPLER_ISR_H

#include "FreeRTOS.h"
#include "queue.h"
#include "datalogger_types.h"
extern QueueHandle_t sample_queue;

/* Starts a hardware timer (TIMx, not TIM4 -- that one is the HAL timebase)
 * that interrupts at SAMPLE_RATE_HZ and calls sampler_timer_callback() from
 * its ISR. */
void sampler_isr_init(void);

/* Called from the timer ISR. Reads one sample and pushes it to
 * sample_queue. Runs in interrupt context -- every FreeRTOS call made here
 * MUST be the ...FromISR variant. */
void sampler_timer_callback(void);
void sampler_sample_ready_from_isr(const sensor_sample_t *sample);
#endif /* SAMPLER_ISR_H */


