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
#include "task_uart.h"
#include "task_uart_attribute.h"
#include "task_uart_interface.h"

/********************** macros and definitions *******************************/

/********************** internal data declaration ****************************/
task_uart_dta_t task_uart_dta;
/********************** internal data declaration ****************************/

/********************** internal functions declaration ***********************/

/********************** internal data definition *****************************/

/********************** external data declaration ****************************/

/********************** external functions definition ************************/
/* Interface functions */
void open_uart(UART_HandleTypeDef *h_uart_device)
{
	BaseType_t ret;
	task_uart_dta_t *p_task_uart_dta = &task_uart_dta;

	p_task_uart_dta->device_id = h_uart_device;
	p_task_uart_dta->rx_isr_idx = 0u;
	memset(&p_task_uart_dta->status, 0, sizeof(p_task_uart_dta->status));

	p_task_uart_dta->queue_tx = xQueueCreate(5, sizeof(task_uart_spool_item_t));
	configASSERT(NULL != p_task_uart_dta->queue_tx);
	vQueueAddToRegistry(p_task_uart_dta->queue_tx, "Task UART Tx Queue Handle");

	p_task_uart_dta->queue_rx = xQueueCreate(5, sizeof(task_uart_spool_item_t));
	configASSERT(NULL != p_task_uart_dta->queue_rx);
	vQueueAddToRegistry(p_task_uart_dta->queue_rx, "Task UART Rx Queue Handle");

	/* Semáforos binarios: Give desde la ISR, Take desde el Gatekeeper
	* (patrón Asynchronous). */
	p_task_uart_dta->sem_tx_done = xSemaphoreCreateBinary();
	configASSERT(NULL != p_task_uart_dta->sem_tx_done);

	p_task_uart_dta->sem_rx_line = xSemaphoreCreateBinary();
	configASSERT(NULL != p_task_uart_dta->sem_rx_line);

	ret = xTaskCreate(task_uart_tx, "Task UART Tx", (2 * configMINIMAL_STACK_SIZE),
									(void *)p_task_uart_dta,
									(tskIDLE_PRIORITY + 2ul), &p_task_uart_dta->task_tx);
	configASSERT(pdPASS == ret);

	ret = xTaskCreate(task_uart_rx, "Task UART Rx", (2 * configMINIMAL_STACK_SIZE),
									(void *)p_task_uart_dta,
									(tskIDLE_PRIORITY + 2ul), &p_task_uart_dta->task_rx);
	configASSERT(pdPASS == ret);

	/* Arranca la recepción por interrupción del primer byte; cada byte
	* siguiente se re-arma desde HAL_UART_RxCpltCallback(). */
	HAL_UART_Receive_IT(p_task_uart_dta->device_id, &p_task_uart_dta->rx_isr_byte, 1u);
}

void release_uart(UART_HandleTypeDef *h_uart_device)
{
	task_uart_dta_t *p_task_uart_dta = &task_uart_dta;
	task_uart_spool_item_t item;

	if (p_task_uart_dta->device_id == h_uart_device)
	{
		HAL_UART_AbortReceive_IT(p_task_uart_dta->device_id);

		vTaskDelete(p_task_uart_dta->task_tx);
		vTaskDelete(p_task_uart_dta->task_rx);

		/* Drenar y liberar cualquier buffer que haya quedado pendiente,
		* para no perder memoria de heap al cerrar el driver. */
		while (pdTRUE == xQueueReceive(p_task_uart_dta->queue_tx, &item, 0))
		{
			vPortFree(item.p_buff);
		}
		while (pdTRUE == xQueueReceive(p_task_uart_dta->queue_rx, &item, 0))
		{
			vPortFree(item.p_buff);
		}

		vQueueUnregisterQueue(p_task_uart_dta->queue_tx);
		vQueueDelete(p_task_uart_dta->queue_tx);
		vQueueUnregisterQueue(p_task_uart_dta->queue_rx);
		vQueueDelete(p_task_uart_dta->queue_rx);

		vSemaphoreDelete(p_task_uart_dta->sem_tx_done);
		vSemaphoreDelete(p_task_uart_dta->sem_rx_line);

		p_task_uart_dta->device_id = NULL;
	}
}

BaseType_t write_uart(UART_HandleTypeDef *h_uart_device, const uint8_t *p_data, uint16_t len)
{
	task_uart_dta_t *p_task_uart_dta = &task_uart_dta;
	BaseType_t ret = pdFALSE;

	if ((p_task_uart_dta->device_id == h_uart_device) && (NULL != p_data) && (0u != len))
	{
		task_uart_spool_item_t item;

		/* Spooler de allocation Dynamic: el buffer del que llama puede ser
		* transitorio (una variable local), así que se encola una copia
		* propia en el heap. */
		item.p_buff = (uint8_t *)pvPortMalloc(len);
		if (NULL != item.p_buff)
		{
			memcpy(item.p_buff, p_data, len);
			item.len = len;

			ret = xQueueSend(p_task_uart_dta->queue_tx, &item, portMAX_DELAY);
			if (pdTRUE != ret)
			{
				vPortFree(item.p_buff);
			}
		}
	}

	return ret;
}

BaseType_t read_uart(UART_HandleTypeDef *h_uart_device, uint8_t **pp_data, uint16_t *p_len, TickType_t timeout)
{
	task_uart_dta_t *p_task_uart_dta = &task_uart_dta;
	BaseType_t ret = pdFALSE;

	if ((p_task_uart_dta->device_id == h_uart_device) && (NULL != pp_data) && (NULL != p_len))
	{
		task_uart_spool_item_t item;

		ret = xQueueReceive(p_task_uart_dta->queue_rx, &item, timeout);
		if (pdTRUE == ret)
		{
			/* La propiedad de item.p_buff pasa a quien llama a partir de acá. */
			*pp_data = item.p_buff;
			*p_len = item.len;
		}
	}

	return ret;
}

void ioctl_uart(UART_HandleTypeDef *h_uart_device, task_uart_ioctl_cmd_t cmd, void *p_arg)
{
	task_uart_dta_t *p_task_uart_dta = &task_uart_dta;

	if (p_task_uart_dta->device_id != h_uart_device)
	{
		return;
	}

	switch (cmd)
	{
	case IOCTL_UART_CMD_GET_STATUS:
		if (NULL != p_arg)
		{
			taskENTER_CRITICAL();
			*(task_uart_status_t *)p_arg = p_task_uart_dta->status;
			taskEXIT_CRITICAL();
		}
		break;

	case IOCTL_UART_CMD_FLUSH_RX:
	{
		task_uart_spool_item_t item;
		while (pdTRUE == xQueueReceive(p_task_uart_dta->queue_rx, &item, 0))
		{
			vPortFree(item.p_buff);
		}
		break;
	}

	default:
		break;
	}
}

/********************** end of file ******************************************/
