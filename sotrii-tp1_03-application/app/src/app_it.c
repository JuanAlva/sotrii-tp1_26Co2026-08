/*
 * Copyright (c) 2026 Juan Manuel Cruz <jcruz@fi.uba.ar> <jcruz@frba.utn.edu.ar>.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * @author : Juan Manuel Cruz <jcruz@fi.uba.ar> <jcruz@frba.utn.edu.ar>
 */

/********************** inclusions *******************************************/
/* Project includes */
#include "main.h"
#include "cmsis_os.h"

/* Demo includes */
#include "logger.h"
#include "dwt.h"

/* Application & Tasks includes */
#include "board.h"
#include "task_adc_attribute.h"
/********************** macros and definitions *******************************/
#define HAL_XXXX_CALLBACK_CNT_INI			0ul
#define HAL_XXXX_CALLBACK_RUNTIME_US_INI	0ul

/********************** internal data declaration ****************************/

/********************** internal functions declaration ***********************/

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/
volatile bool hal_xxxx_callback_flag;
volatile uint32_t hal_xxxx_callback_cnt;
volatile uint32_t hal_xxxx_callback_runtime_us;

volatile uint32_t hal_xxxx_buffer;
volatile uint32_t hal_xxxx_index;

/********************** external functions definition ************************/
void app_it_init(void)
{
	/* Init to be done */

	/* Protect shared resource */
	__asm("CPSID i");	/* disable interrupts */

	hal_xxxx_callback_flag = false;
	hal_xxxx_callback_cnt = HAL_XXXX_CALLBACK_CNT_INI;
	hal_xxxx_callback_runtime_us = HAL_XXXX_CALLBACK_RUNTIME_US_INI;

	__asm("CPSIE i");	/* enable interrupts */
}

/**
  * @brief  EXTI line detection callbacks.
  * @param  GPIO_Pin Specifies the pins connected EXTI line
  * @retval None
  */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
	// Check which version of the gpio triggered this callback
	if (GPIO_Pin == BTN_A_PIN)
	{
		/* Work to be done. */
	}
}

/**
  * @brief  Regular conversion complete callback in non blocking mode
  * @param  hadc pointer to a ADC_HandleTypeDef structure that contains
  *         the configuration information for the specified ADC.
  * @retval None
  */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
	// Check which version of the adc triggered this callback
	if (hadc->Instance == ADC1)
	{
		BaseType_t higher_priority_task_woken = pdFALSE;
		BaseType_t queued;
		task_adc_sample_t sample;
		UBaseType_t saved_int_status;

		hal_xxxx_callback_flag = true;
		hal_xxxx_callback_cnt++;
		hal_xxxx_callback_runtime_us = cycle_counter_get_time_us();

		/* Copiamos el word del DMA antes de que la próxima conversión
		* (ya en curso, ContinuousConvMode = ENABLE) lo vuelva a pisar. */
		sample.raw = task_adc_dta.dma_raw;
		sample.tick = xTaskGetTickCountFromISR();

		/* "Latest Input Only": overwrite siempre tiene éxito, incluso si
		* el buzón ya tenía una muestra sin leer. */
		xQueueOverwriteFromISR(task_adc_dta.queue_latest, &sample, &higher_priority_task_woken);

		/* Spooler histórico: si está lleno, se descarta y se cuenta. */
		queued = xQueueSendFromISR(task_adc_dta.queue_log, &sample, &higher_priority_task_woken);

		/* Sección crítica ISR-safe: status también se lee desde ioctl_adc()
		* (contexto de tarea) bajo taskENTER_CRITICAL()/taskEXIT_CRITICAL(). */
		saved_int_status = taskENTER_CRITICAL_FROM_ISR();
		task_adc_dta.status.conv_cnt++;
		if (sample.raw < task_adc_dta.status.min_raw)
		{
			task_adc_dta.status.min_raw = sample.raw;
		}
		if (sample.raw > task_adc_dta.status.max_raw)
		{
			task_adc_dta.status.max_raw = sample.raw;
		}
		if (pdTRUE != queued)
		{
			task_adc_dta.status.dropped_log_cnt++;
		}
		taskEXIT_CRITICAL_FROM_ISR(saved_int_status);

		portYIELD_FROM_ISR(higher_priority_task_woken);
	}
}

/********************** end of file ******************************************/
