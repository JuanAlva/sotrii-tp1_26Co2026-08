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

#ifndef TASK_ADC_ATTRIBUTE_H_
#define TASK_ADC_ATTRIBUTE_H_

/********************** CPP guard ********************************************/
#ifdef __cplusplus
extern "C" {
#endif

/********************** inclusions *******************************************/
#define TASK_ADC_LOG_QUEUE_LEN        (16u)
/********************** macros ***********************************************/

/********************** typedef **********************************************/
/* Comandos aceptados por ioctl_adc() */
typedef enum
{
      IOCTL_ADC_CMD_GET_STATUS = 0,   /* p_arg: task_adc_status_t* (salida) */
      IOCTL_ADC_CMD_START,            /* p_arg: no se usa, (re)arranca la adquisición DMA */
      IOCTL_ADC_CMD_STOP              /* p_arg: no se usa, detiene la adquisición DMA */
} task_adc_ioctl_cmd_t;

typedef struct
{
	uint32_t        conv_cnt;
	uint32_t        dropped_log_cnt;        /* muestras que no entraron en queue_log */
	uint16_t        min_raw;
	uint16_t        max_raw;

	uint32_t        read_adc_wcet_us;       /* peor tiempo visto en read_adc() */
	uint32_t        ioctl_adc_wcet_us;      /* peor tiempo visto en ioctl_adc() */
} task_adc_status_t;

/* Una muestra de ADC tal como viaja por las dos colas. */
typedef struct
{
	uint16_t        raw;
	uint32_t        tick;
} task_adc_sample_t;

/* Structure of Task */
typedef struct
{
ADC_HandleTypeDef       *device_id;

/* Un solo half-word que el DMA circular sobreescribe sin parar. Solo
* HAL_ADC_ConvCpltCallback() (ISR) lo lee, copiándolo de inmediato antes
* de que la próxima conversión lo pise. */
volatile uint16_t       dma_raw;

TaskHandle_t            task_rx;

/* Buzón "Latest Input Only": cola de longitud 1. El productor siempre
* usa xQueueOverwriteFromISR(), así que read_adc() nunca bloquea
* esperando historial que no le importa. Allocation Static. */
QueueHandle_t           queue_latest;
StaticQueue_t           queue_latest_cb;
uint8_t                 queue_latest_storage[sizeof(task_adc_sample_t)];

/* Segunda cola: Data Spooler histórico, drenado por task_adc_rx.
* También Allocation Static. */
QueueHandle_t           queue_log;
StaticQueue_t           queue_log_cb;
uint8_t                 queue_log_storage[TASK_ADC_LOG_QUEUE_LEN * sizeof(task_adc_sample_t)];

volatile bool           running;

task_adc_status_t       status;
} task_adc_dta_t;


/* Structure of ADC Tx */


/********************** external data declaration ****************************/
extern task_adc_dta_t task_adc_dta;
/********************** external functions declaration ***********************/

/********************** End of CPP guard *************************************/
#ifdef __cplusplus
}
#endif

#endif /* TASK_ADC_ATTRIBUTE_H_ */

/********************** end of file ******************************************/
