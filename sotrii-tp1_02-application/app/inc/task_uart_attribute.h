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

#ifndef TASK_UART_ATTRIBUTE_H_
#define TASK_UART_ATTRIBUTE_H_

/********************** CPP guard ********************************************/
#ifdef __cplusplus
extern "C" {
#endif

/********************** inclusions *******************************************/
#define TASK_UART_RX_LINE_MAXLEN      (64u)
/********************** macros ***********************************************/

/********************** typedef **********************************************/
/* Comandos aceptados por ioctl_uart() */
typedef enum
{
      IOCTL_UART_CMD_GET_STATUS = 0,  /* p_arg: task_uart_status_t* (salida) */
      IOCTL_UART_CMD_FLUSH_RX                 /* p_arg: no se usa */
} task_uart_ioctl_cmd_t;

/* Contadores de diagnóstico */
typedef struct
{
      uint32_t        tx_ok_cnt;
      uint32_t        tx_err_cnt;
      uint32_t        tx_wcet_us;
      uint32_t        rx_frame_cnt;
      uint32_t        rx_overflow_cnt;        /* frames descartados: cola llena o malloc falló */
      uint32_t        rx_wcet_us;
} task_uart_status_t;

/* Un item que viaja por queue_tx / queue_rx: un buffer alocado en el heap +
 * su longitud. Quien lo saca de la cola es responsable de eventualmente
 * hacer vPortFree() sobre p_buff. */
typedef struct
{
      uint8_t         *p_buff;
      uint16_t        len;
} task_uart_spool_item_t;

/* Structure of Task */
typedef struct
{
      UART_HandleTypeDef      *device_id;

      TaskHandle_t            task_tx;
      QueueHandle_t           queue_tx;               /* task_uart_spool_item_t */
      SemaphoreHandle_t       sem_tx_done;    /* dado desde HAL_UART_TxCpltCallback (ISR) */

      TaskHandle_t            task_rx;
      QueueHandle_t           queue_rx;               /* task_uart_spool_item_t */
      SemaphoreHandle_t       sem_rx_line;    /* dado desde HAL_UART_RxCpltCallback (ISR) */

      /* Acumulador del lado ISR. Solo lo tocan HAL_UART_RxCpltCallback()
       * (contexto de interrupción) y task_uart_rx() una vez señalizada,
       * siempre dentro de taskENTER_CRITICAL_FROM_ISR()/taskENTER_CRITICAL(). */
      uint8_t                 rx_isr_buff[TASK_UART_RX_LINE_MAXLEN];
      uint16_t                rx_isr_idx;
      uint8_t                 rx_isr_byte;    /* variable de 1 byte para HAL_UART_Receive_IT */

      task_uart_status_t      status;
} task_uart_dta_t;


/********************** external data declaration ****************************/
extern task_uart_dta_t task_uart_dta;
/********************** external functions declaration ***********************/

/********************** End of CPP guard *************************************/
#ifdef __cplusplus
}
#endif

#endif /* TASK_UART_ATTRIBUTE_H_ */

/********************** end of file ******************************************/
