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
#include <string.h>

/* Demo includes */
#include "logger.h"
#include "dwt.h"

/* Application & Tasks includes */
#include "board.h"
#include "app.h"
#include "app_it.h"
#include "task_adc.h"
#include "task_adc_attribute.h"
#include "task_adc_interface.h"

/********************** macros and definitions *******************************/

/********************** internal data declaration ****************************/
task_adc_dta_t task_adc_dta;
/********************** internal data declaration ****************************/

/********************** internal functions declaration ***********************/

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/

/********************** external functions definition ************************/
/* Interface functions */
void open_adc(ADC_HandleTypeDef *h_adc_device)
{
	BaseType_t ret;
	task_adc_dta_t *p_task_adc_dta = &task_adc_dta;

	p_task_adc_dta->device_id = h_adc_device;
	p_task_adc_dta->dma_raw = 0u;
	p_task_adc_dta->running = false;

	memset(&p_task_adc_dta->status, 0, sizeof(p_task_adc_dta->status));
	p_task_adc_dta->status.min_raw = 0xFFFFu;

	p_task_adc_dta->queue_latest = xQueueCreateStatic(1, sizeof(task_adc_sample_t),
																									 p_task_adc_dta->queue_latest_storage,
																									 &p_task_adc_dta->queue_latest_cb);
	configASSERT(NULL != p_task_adc_dta->queue_latest);
	vQueueAddToRegistry(p_task_adc_dta->queue_latest, "Task ADC Latest Queue Handle");

	p_task_adc_dta->queue_log = xQueueCreateStatic(TASK_ADC_LOG_QUEUE_LEN, sizeof(task_adc_sample_t),
																								  p_task_adc_dta->queue_log_storage,
																								  &p_task_adc_dta->queue_log_cb);
	configASSERT(NULL != p_task_adc_dta->queue_log);
	vQueueAddToRegistry(p_task_adc_dta->queue_log, "Task ADC Log Queue Handle");

	ret = xTaskCreate(task_adc_rx,
					  "Task ADC Rx",
					  (2 * configMINIMAL_STACK_SIZE),
					  (void *)p_task_adc_dta,
					  (tskIDLE_PRIORITY + 1ul), &p_task_adc_dta->task_rx);
	configASSERT(pdPASS == ret);

	ioctl_adc(h_adc_device, IOCTL_ADC_CMD_START, NULL);
	}

void release_adc(ADC_HandleTypeDef *h_adc_device)
{
	task_adc_dta_t *p_task_adc_dta = &task_adc_dta;

	if (p_task_adc_dta->device_id == h_adc_device)
	{
		ioctl_adc(h_adc_device, IOCTL_ADC_CMD_STOP, NULL);

		vTaskDelete(p_task_adc_dta->task_rx);

		vQueueUnregisterQueue(p_task_adc_dta->queue_latest);
		vQueueDelete(p_task_adc_dta->queue_latest);
		vQueueUnregisterQueue(p_task_adc_dta->queue_log);
		vQueueDelete(p_task_adc_dta->queue_log);

		p_task_adc_dta->device_id = NULL;
	}
}

void write_adc(ADC_HandleTypeDef *h_adc_device)
{
	/* Prevent unused argument(s) compilation warning */
	UNUSED(h_adc_device);
}

BaseType_t read_adc(ADC_HandleTypeDef *h_adc_device, uint16_t *p_raw)
{
	task_adc_dta_t *p_task_adc_dta = &task_adc_dta;
	BaseType_t ret = pdFALSE;

	cycle_counter_reset();

	if ((p_task_adc_dta->device_id == h_adc_device) && (NULL != p_raw))
	{
		task_adc_sample_t sample;

		ret = xQueuePeek(p_task_adc_dta->queue_latest, &sample, 0);
		if (pdTRUE == ret)
		{
			*p_raw = sample.raw;
		}
	}

	{
		uint32_t elapsed_us = cycle_counter_get_time_us();

		taskENTER_CRITICAL();
		if (elapsed_us > p_task_adc_dta->status.read_adc_wcet_us)
		{
			  p_task_adc_dta->status.read_adc_wcet_us = elapsed_us;
		}
		taskEXIT_CRITICAL();
	}

	return ret;
}

void ioctl_adc(ADC_HandleTypeDef *h_adc_device, task_adc_ioctl_cmd_t cmd, void *p_arg)
{
	task_adc_dta_t *p_task_adc_dta = &task_adc_dta;
	uint32_t elapsed_us;

	cycle_counter_reset();

	if (p_task_adc_dta->device_id != h_adc_device)
	{
		return;
	}

	switch (cmd)
	{
		case IOCTL_ADC_CMD_GET_STATUS:
			if (NULL != p_arg)
			{
				taskENTER_CRITICAL();
				*(task_adc_status_t *)p_arg = p_task_adc_dta->status;
				taskEXIT_CRITICAL();
			}
			break;

		case IOCTL_ADC_CMD_START:
			if (!p_task_adc_dta->running)
			{
				if (HAL_OK == HAL_ADC_Start_DMA(p_task_adc_dta->device_id,
											    (uint32_t *)&p_task_adc_dta->dma_raw,
											    1u))
				{
					p_task_adc_dta->running = true;
				}
			}
			break;

		case IOCTL_ADC_CMD_STOP:
			if (p_task_adc_dta->running)
			{
				HAL_ADC_Stop_DMA(p_task_adc_dta->device_id);
				p_task_adc_dta->running = false;
			}
			break;

		default:
			break;
	}

	elapsed_us = cycle_counter_get_time_us();
	taskENTER_CRITICAL();
	if (elapsed_us > p_task_adc_dta->status.ioctl_adc_wcet_us)
	{
		  p_task_adc_dta->status.ioctl_adc_wcet_us = elapsed_us;
	}
	taskEXIT_CRITICAL();
}

/********************** end of file ******************************************/
