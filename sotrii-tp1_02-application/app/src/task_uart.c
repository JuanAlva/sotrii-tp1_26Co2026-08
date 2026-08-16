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
#include "task_uart_attribute.h"

/********************** macros and definitions *******************************/
#define G_TASK_XXXX_CNT_INI	0ul
#define G_TASK_XXXX_RUNTIME_US_INI	0ul

#define TASK_XXXX_DEL_ZERO	(pdMS_TO_TICKS(0ul))
#define TASK_XXXX_DEL_MAX	(pdMS_TO_TICKS(250ul))

/********************** internal data declaration ****************************/

/********************** internal data declaration ****************************/

/********************** internal functions declaration ***********************/
void task_uart_tx(void *parameters);
void task_uart_rx(void *parameters);

/********************** internal data definition *****************************/
const char *p_task_uart_tx_wait_250mS	= "   ==> Task UART TX - Wait:   250mS";
const char *p_task_uart_rx_wait_250mS	= "   ==> Task UART RX - Wait:   250mS";

/********************** external data declaration ****************************/
uint32_t g_task_xxxx_tx_cnt;
uint32_t g_task_xxxx_tx_runtime_us;

uint32_t g_task_xxxx_rx_cnt;
uint32_t g_task_xxxx_rx_runtime_us;

/********************** external functions definition ************************/
/* Task UART TX thread */
void task_uart_tx(void *parameters)
{
	task_uart_dta_t *p_task_uart_dta = (task_uart_dta_t *)parameters;

	/*  Declare & Initialize Task Function variables */
	g_task_xxxx_tx_cnt = G_TASK_XXXX_CNT_INI;
	g_task_xxxx_tx_runtime_us = G_TASK_XXXX_RUNTIME_US_INI;

	/* Print out: Task Initialized */
	LOGGER_INFO(" ");
	LOGGER_INFO("%s is running - Tick [mS] = %3d", pcTaskGetName(NULL), (int)xTaskGetTickCount());

	/* As per most tasks, this task is implemented in an infinite loop. */
	for (;;)
	{
		task_uart_spool_item_t item;

		/* Update Task Counter */
		g_task_xxxx_tx_cnt++;

		xQueueReceive(p_task_uart_dta->queue_tx, &item, portMAX_DELAY);

		cycle_counter_reset();

		if (HAL_OK == HAL_UART_Transmit_IT(p_task_uart_dta->device_id, item.p_buff, item.len))
		{
			if (pdTRUE == xSemaphoreTake(p_task_uart_dta->sem_tx_done, pdMS_TO_TICKS(200)))
			{
				  taskENTER_CRITICAL();
				  p_task_uart_dta->status.tx_ok_cnt++;
				  taskEXIT_CRITICAL();
			}
			else
			{
				  taskENTER_CRITICAL();
				  p_task_uart_dta->status.tx_err_cnt++;
				  taskEXIT_CRITICAL();
			}
		}
		else
		{
			taskENTER_CRITICAL();
			p_task_uart_dta->status.tx_err_cnt++;
			taskEXIT_CRITICAL();
		}

		/* El spooler termina su trabajo apenas se transmitió el frame. */
		vPortFree(item.p_buff);

		g_task_xxxx_tx_runtime_us = cycle_counter_get_time_us();

		taskENTER_CRITICAL();
		if (g_task_xxxx_tx_runtime_us > p_task_uart_dta->status.tx_wcet_us)
		{
			p_task_uart_dta->status.tx_wcet_us = g_task_xxxx_tx_runtime_us;
		}
		taskEXIT_CRITICAL();
	}
}

/* Task UART RX thread */
void task_uart_rx(void *parameters)
{
	task_uart_dta_t *p_task_uart_dta = (task_uart_dta_t *)parameters;

	/*  Declare & Initialize Task Function variables */
	g_task_xxxx_rx_cnt = G_TASK_XXXX_CNT_INI;
	g_task_xxxx_rx_runtime_us = G_TASK_XXXX_RUNTIME_US_INI;

	/* Print out: Task Initialized */
	LOGGER_INFO(" ");
	LOGGER_INFO("%s is running - Tick [mS] = %3d", pcTaskGetName(NULL), (int)xTaskGetTickCount());

	/* As per most tasks, this task is implemented in an infinite loop. */
	for (;;)
	{
		/* Update Task Counter */
		g_task_xxxx_rx_cnt++;

		if (pdTRUE == xSemaphoreTake(p_task_uart_dta->sem_rx_line, portMAX_DELAY))
		{
			uint16_t len;

			cycle_counter_reset();

			/* Sección crítica: rx_isr_buff/rx_isr_idx también los toca
			* HAL_UART_RxCpltCallback() (contexto ISR). */
			taskENTER_CRITICAL();
			len = p_task_uart_dta->rx_isr_idx;
			taskEXIT_CRITICAL();

			if (0u < len)
			{
				uint8_t *p_copy = (uint8_t *)pvPortMalloc(len);

				if (NULL != p_copy)
				{
					task_uart_spool_item_t item;

					taskENTER_CRITICAL();
					memcpy(p_copy, p_task_uart_dta->rx_isr_buff, len);
					p_task_uart_dta->rx_isr_idx = 0u;       /* buffer liberado para la ISR */
					taskEXIT_CRITICAL();

					item.p_buff = p_copy;
					item.len = len;

					if (pdTRUE == xQueueSend(p_task_uart_dta->queue_rx, &item, 0))
					{
						taskENTER_CRITICAL();
						p_task_uart_dta->status.rx_frame_cnt++;
						taskEXIT_CRITICAL();
					}
					else
					{
						vPortFree(p_copy);
						taskENTER_CRITICAL();
						p_task_uart_dta->status.rx_overflow_cnt++;
						taskEXIT_CRITICAL();
					}
				}
			}

			HAL_GPIO_TogglePin(LED_A_PORT, LED_A_PIN);

			g_task_xxxx_rx_runtime_us = cycle_counter_get_time_us();

			taskENTER_CRITICAL();
			if (g_task_xxxx_rx_runtime_us > p_task_uart_dta->status.rx_wcet_us)
			{
				p_task_uart_dta->status.rx_wcet_us = g_task_xxxx_rx_runtime_us;
			}
			taskEXIT_CRITICAL();
		}
	}
}

/********************** end of file ******************************************/
