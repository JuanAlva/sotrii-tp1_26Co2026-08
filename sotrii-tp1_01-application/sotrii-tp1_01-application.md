# Ejercicio 1

## Resumen

Este código fuente implementa una arquitectura de sistema basado en eventos (Event-Triggered System) utilizando el sistema operativo de tiempo real FreeRTOS en lenguaje C. El sistema está diseñado principalmente para manejar tareas concurrentes y gestionar la comunicación I2C de forma asíncrona mediante colas de mensajes.

## Contenido

A continuación, se detalla el funcionamiento de cada uno de los componentes proporcionados:

### Inicialización y Configuración

#### `app.c`

Este archivo es el punto de entrada de la aplicación y se encarga de la configuración inicial de los recursos.
- **Función `app_init`:** Inicializa las variables globales del sistema, como los contadores de "ticks", tiempos inactivos y desbordamientos de pila.
- **Creación de tareas:** Crea las tareas principales de la aplicación, `Task Sender` y `Task Receiver`, asignándoles a ambas la prioridad 1 (`tskIDLE_PRIORITY + 1ul`).
- **Inicialización de periféricos:** Llama a la función `open_i2c` para inicializar el controlador I2C.
- **Interrupciones:** Llama a `app_it_init` para inicializar las interrupciones del sistema.

#### `app_it.c`

Contiene la lógica para el manejo de las interrupciones asíncronas del hardware.
- **Protección de recursos:** La función `app_it_init` incluye instrucciones en ensamblador (`__asm("CPSID i")` y `__asm("CPSIE i")`) para deshabilitar y habilitar las interrupciones globalmente, lo cual es útil para proteger recursos compartidos durante la inicialización.
- **Callbacks externos:** Define la función `HAL_GPIO_EXTI_Callback`, que se ejecuta al detectar una interrupción externa, verificando específicamente si el pin activado es el del botón principal (`BTN_A_PIN`).

### Ganchos del Sistema (Fuente 3 - `freertos.c`)
Este archivo define funciones "hook" (ganchos) integradas en FreeRTOS para monitorear el estado interno del sistema operativo.
- **Idle Hook (`vApplicationIdleHook`):** Se ejecuta cuando no hay tareas de mayor prioridad listas, incrementando un contador de inactividad (`g_task_idle_cnt`).
- **Tick Hook (`vApplicationTickHook`):** Se ejecuta en cada interrupción del "tick" del reloj de FreeRTOS, incrementando el contador global `g_app_tick_cnt`.
- **Stack Overflow Hook (`vApplicationStackOverflowHook`):** Captura errores críticos de desbordamiento de memoria de la pila, deteniendo la ejecución temporalmente (`configASSERT( 0 )`) para depuración y actualizando su propio contador.

### Comunicación I2C
El sistema utiliza un enfoque de productor-consumidor para la comunicación I2C, aislando las llamadas al hardware en tareas específicas para evitar bloquear la ejecución principal.

#### `task_i2c_interface.c`

Actúa como una API que envuelve las interacciones con el bus I2C.
- **Inicialización (`open_i2c`):** Crea dinámicamente dos colas de mensajes en FreeRTOS: `queue_tx` (con capacidad para 5 elementos) y `queue_rx` (con capacidad para 10 elementos).
Posteriormente, crea las tareas encargadas de la transmisión (`task_i2c_tx`) y la recepción (`task_i2c_rx`).
- **Transmisión segura (`write_i2c`):** En lugar de escribir directamente en el bus, empaqueta la dirección del dispositivo y los datos en una estructura (`task_i2c_tx_dta`) y los envía a la cola `queue_tx` para que la tarea I2C los procese de manera asíncrona.
- **Limpieza (`release_i2c`):** Permite desregistrar, vaciar y eliminar tanto las colas como las tareas de transmisión y recepción, liberando los recursos de memoria asociados al I2C.

#### `task_i2c.c`

Implementa la lógica de bajo nivel (driver) en formato de tareas continuas.
- **Tarea TX (`task_i2c_tx`):** Se ejecuta en un bucle infinito donde se bloquea esperando mensajes en la cola `queue_tx` (`xQueueReceive`). Al recibir un mensaje, desplaza la dirección un bit a la izquierda (`address << 1`) y ejecuta la transmisión usando la librería HAL (`HAL_I2C_Master_Transmit`). Luego, espera un tiempo máximo de 250ms.
- **Tarea RX (`task_i2c_rx`):** Actualmente está implementada en un bucle infinito que alterna el estado de un LED conectado al pin `LED_A_PIN` de `LED_A_PORT` y luego aguarda 250ms.

### Tareas de la Aplicación (Productor y Consumidor)
#### `task_sender.c`
Representa al hilo productor de la aplicación.
- **Funcionamiento:** En un bucle infinito, esta tarea genera datos que cambian lógicamente alternando el estado de un byte (complemento a 1: `dev_data = ~dev_data`) cuyo valor inicial es `0x55`.
- **Destino:** Envía estos datos a la dirección I2C `0x27` (configuración típica para un módulo LCD Serial con chip PCF8574) mediante la interfaz `write_i2c`.
- **Temporización:** Al final de cada ciclo, incluye un retardo de 250 milisegundos (`TASK_SENDER_DEL_MAX`).

#### `task_receiver.c`

Representa una tarea de consumo/monitoreo general.
- **Funcionamiento:** Se ejecuta en un bucle infinito donde actualiza su contador interno `g_task_receiver_cnt` y registra un mensaje indicando que se encuentra a la espera.
- **Temporización:** Al igual que la tarea emisora, espera de manera no bloqueante por un período de 250 milisegundos en cada iteración.

### Resumen de la Interacción del Sistema

El flujo principal de datos sigue esta arquitectura:
1. **Generación:** `task_sender` crea el dato.
2. **Encolamiento:** El dato se pasa a `write_i2c`, que lo inserta de forma segura en `queue_tx`.
3. **Transmisión Física:** La tarea dedicada `task_i2c_tx` extrae el dato de la cola y se apropia del bus I2C para enviar la información al módulo externo.

---

## Implementación final (Paso 06)

Device driver de I2C1 completado con:
- **Patrón:** Synchronous — `read_i2c()`/`write_i2c()` bloquean al llamador hasta que el Gatekeeper atiende la solicitud.
- **Gestión:** Polling (`HAL_I2C_Master_Transmit`/`HAL_I2C_Master_Receive`).
- **Almacenamiento:** `queue_tx`/`queue_rx` (Queue simple).
- **Sección crítica:** `mutex_bus` (Semáforo Mutex Take/Give) serializa el acceso al bus I2C1 entre `task_i2c_tx` y `task_i2c_rx`.
- **Interfaz completa:** `open_i2c`, `release_i2c`, `write_i2c`, `read_i2c`, `ioctl_i2c` (`GET_STATUS`, `CLEAR_RX_QUEUE`).

### Medición de WCET

| Función / camino medido | Mecanismo | WCET observado |
| --- | --- | --- |
| `task_i2c_tx` (encolado + `HAL_I2C_Master_Transmit`) | `status.tx_wcet_us` | 189 us |
| `task_i2c_rx` (`HAL_I2C_Master_Receive` + encolado) | `status.rx_wcet_us` | 190 us |