# Análisis del Código Fuente: Sistema Basado en Eventos (UART + FreeRTOS)

Este conjunto de archivos implementa la estructura de un sistema operativo en tiempo real utilizando **FreeRTOS**. La aplicación está diseñada bajo el paradigma de Sistemas Disparados por Eventos (ETS) para gestionar tareas concurrentes y prepararse para la comunicación por UART.

A continuación, se detalla el funcionamiento de cada componente:

## 1. Inicialización del Sistema y Aplicación Principal (`app.c`)
Este archivo es el núcleo de la configuración de la aplicación .
*   **`app_init(void)`:** Se encarga de inicializar las variables globales y de telemetría (como el contador de ticks y de inactividad) .
*   **Gestión de Tareas:** Crea dos tareas principales: `Task Sender` y `Task Receiver`, asignándoles a ambas una prioridad base (`tskIDLE_PRIORITY + 1ul`) y reservando espacio en la pila de memoria .
*   **Configuración de Hardware:** Invoca la inicialización del controlador de interrupciones (`app_it_init`) y del periférico UART (`open_uart(&huart2)`) .

## 2. Gestión de Interrupciones (`app_it.c`)
Contiene las Rutinas de Servicio de Interrupción (ISR) y callbacks de hardware .
*   **Seguridad:** En `app_it_init`, deshabilita las interrupciones globalmente (`__asm("CPSID i")`) antes de inicializar variables sensibles, y las vuelve a habilitar (`__asm("CPSIE i")`) al finalizar .
*   **Callback UART (`HAL_UART_TxCpltCallback`):** Detecta cuando se completa una transmisión de hardware a través de `USART2`. Al activarse, levanta una bandera (`hal_xxxx_callback_flag`), incrementa un contador y calcula el tiempo de ejecución midiendo los ciclos del sistema .
*   **Botón Externo:** Incluye un manejador vacío (`HAL_GPIO_EXTI_Callback`) para eventos externos, como presionar el `BTN_A_PIN` .

## 3. Ganchos del Sistema Operativo (`freertos.c`)
Implementa funciones de "Hook" (ganchos) que FreeRTOS ejecuta en eventos específicos del sistema operativo .
*   **`vApplicationIdleHook`:** Se ejecuta cuando el procesador no tiene tareas de mayor prioridad listas. Incrementa un contador de inactividad (`g_task_idle_cnt`), útil para calcular la carga de la CPU .
*   **`vApplicationTickHook`:** Llamada por la interrupción periódica (tick) del sistema, actualizando su propio contador (`g_app_tick_cnt`) .
*   **`vApplicationStackOverflowHook`:** Funciona como mecanismo de seguridad. Si una tarea excede su memoria de pila asignada, el sistema entra en una sección crítica y detiene la ejecución (`configASSERT(0)`) para facilitar la depuración .

## 4. Tareas de Aplicación Nivel Alto (`task_sender.c` y `task_receiver.c`)
Representan la lógica de productor y consumidor de la aplicación.
*   **`task_sender`:** Se ejecuta en un bucle infinito . En cada ciclo, incrementa un contador, emite un mensaje por el logger informando que entra en espera, y suspiende su ejecución por 250 milisegundos (`TASK_SENDER_DEL_MAX`) cediendo control al sistema operativo .
*   **`task_receiver`:** De forma análoga, esta tarea incrementa el contador de recepción e imprime un log en consola antes de entrar en estado bloqueado por 250ms .

## 5. Tareas de Bajo Nivel UART (`task_uart.c`)
Define las tareas dedicadas a operar directamente el puerto serial.
*   **`task_uart_tx` y `task_uart_rx`:** Ambas operan de manera similar en bucles infinitos . En cada iteración:
    *   Incrementan su respectivo contador de tarea .
    *   Restablecen un contador de ciclos para medir el tiempo .
    *   Alternan el estado de un pin del microcontrolador (`LED_A_PIN`) que funciona como indicador de actividad (Heartbeat) .
    *   Miden y almacenan el tiempo de ejecución (`cycle_counter_get_time_us()`), y finalmente introducen un retardo de 250ms (`TASK_XXXX_DEL_MAX`) .

## 6. Capa de Abstracción UART (`task_uart_interface.c`)
Este archivo proporciona una interfaz genérica (API) para interactuar con el periférico UART, separando las tareas de alto nivel del hardware subyacente .
*   Provee las firmas para `open_uart`, `release_uart`, `write_uart`, `read_uart` e `ioctl_uart` .
*   **Estado actual:** En esta versión del código fuente, las funciones se encuentran vacías (stubs) y utilizan la macro `UNUSED()` para evitar advertencias de compilación . Sirven como plantilla ("placeholder") diseñadas para ser implementadas en etapas posteriores del desarrollo .

---
## Implementación final (Paso 06)

Device driver de USART2 completado con:
- **Patrón:** Asynchronous — `write_uart()` encola y devuelve de inmediato; `task_uart_tx` transmite en segundo plano. `read_uart()` entrega líneas armadas por la ISR de recepción.
- **Gestión:** Interrupt (`HAL_UART_Transmit_IT`/`HAL_UART_Receive_IT` byte a byte).
- **Almacenamiento:** Queue with Input/Output Data Spooler, **allocation Dynamic** (`pvPortMalloc`/`vPortFree` por frame).
- **Sincronización:** `sem_tx_done` (dado por `HAL_UART_TxCpltCallback`) y `sem_rx_line` (dado por `HAL_UART_RxCpltCallback`).
- **Interfaz completa:** `open_uart`, `release_uart`, `write_uart`, `read_uart`, `ioctl_uart` (`GET_STATUS`, `FLUSH_RX`).

### Medición de WCET

| Función / camino medido | Mecanismo | WCET observado |
| --- | --- | --- |
| `task_uart_tx` (encolado + `HAL_UART_Transmit_IT` + espera de `sem_tx_done`) | `status.tx_wcet_us` | 990 us |
| `task_uart_rx` (copia de línea + `pvPortMalloc` + encolado) | `status.rx_wcet_us` | 23 us |