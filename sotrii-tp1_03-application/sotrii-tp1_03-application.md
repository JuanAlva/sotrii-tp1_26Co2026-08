Este conjunto de archivos en C define la arquitectura de un sistema embebido basado en eventos (Event-Triggered System) utilizando FreeRTOS. Al evaluar los conceptos de concurrencia y la planificación de tareas dentro de este entorno, se puede observar cómo el sistema gestiona la lectura de un conversor analógico-digital (ADC) y delega las tareas del procesador de forma eficiente.

A continuación, se detalla el funcionamiento de cada componente:

### 1. Inicialización Principal (`app.c`)

Este archivo contiene la rutina de inicialización de la aplicación (`app_init`) y se encarga de estructurar el entorno del sistema operativo.

* **Estado global:** Inicializa variables globales para el conteo de *ticks*, tiempo inactivo del sistema y desbordamientos de pila.


* **Planificación de tareas:** Crea el hilo de ejecución `Task Receiver` utilizando la función `xTaskCreate` de FreeRTOS, asignándole una prioridad de nivel 1 (`tskIDLE_PRIORITY + 1ul`).


* **Inicialización de periféricos:** Realiza las llamadas de configuración del hardware mediante la apertura del dispositivo ADC (`open_adc`), la inicialización de interrupciones (`app_it_init`) y el arranque del contador de ciclos.



### 2. Manejo de Interrupciones y Prevención de Condiciones de Carrera (`app_it.c`)

Gestiona los eventos asíncronos originados por el hardware y protege el estado del sistema.

* **Protección de recursos:** La función `app_it_init` deshabilita temporalmente las interrupciones globales a nivel ensamblador (`__asm("CPSID i")`) para inicializar variables críticas y banderas de estado de manera segura. Posteriormente, las vuelve a habilitar (`__asm("CPSIE i")`), evitando posibles condiciones de carrera durante el arranque.


* **Eventos externos:** Implementa `HAL_GPIO_EXTI_Callback` para detectar eventos físicos, como la interacción con un pin configurado para un botón (`BTN_A_PIN`), aunque su lógica de acción está actualmente vacía.


* **Conversión ADC:** Define el *callback* `HAL_ADC_ConvCpltCallback`, el cual se dispara de manera no bloqueante al completarse una conversión en el ADC1. Esta rutina de interrupción levanta la bandera booleana `hal_xxxx_callback_flag`, incrementa un contador y registra el tiempo de ejecución en microsegundos.



### 3. Ganchos de Monitoreo de FreeRTOS (`freertos.c`)

Define *callbacks* internos (*hooks*) del RTOS para auditar el rendimiento y la seguridad de las tareas concurrentes.

* **Monitoreo del sistema:** `vApplicationIdleHook` y `vApplicationTickHook` incrementan contadores globales (`g_task_idle_cnt` y `g_app_tick_cnt`) cada vez que no hay tareas de alta prioridad ejecutándose y en cada interrupción base (*tick*) del sistema operativo, respectivamente.


* **Protección de memoria:** La función `vApplicationStackOverflowHook` actúa como un mecanismo estricto de seguridad. Si el sistema operativo detecta que alguna tarea ha desbordado su espacio asignado en la pila, el programa ingresa a una sección crítica (`taskENTER_CRITICAL()`) y detiene la ejecución del procesador indefinidamente para depuración (`configASSERT( 0 )`).



### 4. Tarea de Recepción ADC (`task_adc.c`)

Contiene la lógica del hilo de ejecución dedicado a interactuar con los datos del ADC.

* La función `task_adc_rx` inicializa sus propios contadores de uso interno y ejecuta un bucle infinito de procesamiento.


* En cada iteración de este bucle, altera físicamente el estado de un LED externo (`HAL_GPIO_TogglePin(LED_A_PORT, LED_A_PIN)`), mide el tiempo de ejecución y entra de manera deliberada en estado de bloqueo durante 250 milisegundos mediante la llamada a `vTaskDelay(TASK_XXXX_DEL_MAX)`. Esta pausa es fundamental para cederle tiempo de ejecución al procesador, permitiendo que otras tareas concurrentes operen sin interrupciones.



### 5. Interfaz del Controlador ADC (`task_adc_interface.c` y `task_adc_interface.h`)

Diseñado para establecer una capa de abstracción de hardware (HAL) para las operaciones de adquisición de datos.

* Actualmente provee una estructura inicializada de funciones *stub* (tales como `open_adc`, `read_adc`, `write_adc`, `release_adc` e `ioctl_adc`), las cuales están definidas pero no ejecutan control real sobre los registros del microcontrolador. Utilizan explícitamente la macro `UNUSED()` en sus parámetros para evitar advertencias de compilación.



### 6. Tarea Receptora Genérica (`task_receiver.c`)

Define un hilo de ejecución concurrente secundario que complementa el ecosistema de la aplicación.

* La rutina `task_receiver` opera mediante un bucle infinito que incrementa periódicamente la variable `g_task_receiver_cnt` y emite un mensaje en consola ("==> Task RECEIVER - Wait: 250mS") indicando su ejecución. Al igual que la tarea de ADC, esta rutina implementa un retardo de 250 milisegundos con `vTaskDelay` al final de cada ciclo, integrándose activamente en el esquema de planificación de FreeRTOS.

---

## Implementación final (Paso 06)

Device driver de ADC1 completado con:
- **Patrón:** Latest Input Only — `read_adc()` usa `xQueuePeek()` sobre `queue_latest` (longitud 1), sobreescrita por DMA vía `xQueueOverwriteFromISR()`.
- **Gestión:** DMA circular, ADC1 continuo, canal único (`PA0`).
- **Almacenamiento:** `queue_latest` + `queue_log` (spooler histórico), ambas **Static allocation**.
- **Gatekeeper:** `task_adc_rx` drena `queue_log` y reporta el valor más reciente.
- **Interfaz completa:** `open_adc`, `release_adc`, `write_adc` (no-op), `read_adc`, `ioctl_adc` (`GET_STATUS`, `START`, `STOP`).

### Medición de WCET

| Función / camino medido | Mecanismo | WCET observado |
| --- | --- | --- |
| `read_adc()` | `status.read_adc_wcet_us` | **0 µs** (sub-microsegundo, por debajo de la resolución del DWT) |
| `ioctl_adc()` | `status.ioctl_adc_wcet_us` | **43 µs** (costo de la única llamada `START`, que ejecuta `HAL_ADC_Start_DMA()`; `GET_STATUS` en régimen normal es más rápido) |