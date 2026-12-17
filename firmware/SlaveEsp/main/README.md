# `main/` — firmware del nodo trasero

Este directorio implementa el nodo Slave de la cisterna. Lee orientación y
aceleración lineal de una BNO08x por SPI2, obtiene el nivel de agua en modo
simulado o mediante Modbus RTU, envía muestras al Master por ESP-NOW y puede
registrar eventos en microSD por SPI3. También puede ejecutar un cliente
auxiliar Wi-Fi/UDP; su ausencia no detiene la adquisición ni ESP-NOW.

El Slave no realiza el cálculo LTR ni el tare: los calcula el Master. La SD,
cuando se habilita, tiene una sola tarea escritora; las tareas de adquisición
y los callbacks entregan registros a una cola sin esperar.

## Archivos

| Archivo | Responsabilidad |
|---|---|
| [`main.cpp`](main.cpp) | Inicialización, adquisición IMU/agua, ESP-NOW, validación de configuración y tareas del nodo. |
| [`node_board.h`](node_board.h) | Vincula los nombres `NODE_*` con opciones de `sdkconfig` y valida pinout/modo de agua. |
| [`network_client.c`](network_client.c) | Búsqueda del AP auxiliar, reportes UDP y procesamiento de comandos recibidos. |
| [`sd_recorder.cpp`](sd_recorder.cpp) | Cola acotada, tarea escritora, contadores y entrega de muestras a `recording::Session`. |
| [`sd_recorder.h`](sd_recorder.h) | API del registrador utilizada por `main.cpp` y los callbacks. |

`network_client.h`, los payloads ESP-NOW, `recording_session.h`,
`node_runtime_config.h` y las validaciones de GPIO pertenecen a
[`../../shared/`](../../shared/); no están definidos en este directorio.

## Configuración efectiva

Las opciones de **menuconfig → Cistable: hardware y comunicación** se generan
como `CONFIG_CISTABLE_*` en `sdkconfig`. `node_board.h` las expone como `NODE_*`
y `main.cpp` las usa al inicializar los periféricos. Los valores fallback de
`node_runtime_config.h` solo aplican cuando no hay un valor de ESP-IDF; no
garantizan que una configuración guardada en `sdkconfig` coincida con ellos.
Verifica el objetivo, GPIO y valores de menú antes de conectar la placa.

El código selecciona SPI2 para la IMU y SPI3 para microSD. Los GPIO se leen de
la configuración, no se fijan en `main.cpp`. Los fallbacks definidos para el
nodo Slave en `node_runtime_config.h` son IMU MOSI/MISO/SCLK/CS/HINT/RST
33/25/26/32/22/23, microSD MOSI/MISO/SCLK/CS 12/13/14/19, RS-485 TX/RX 17/18
y relé GPIO 4. Ajusta y confirma estos valores en menuconfig si el cableado de
la placa difiere. El programa no inicia periféricos si el pinout no está
confirmado o no pasa la validación.

### Parámetros relevantes

Los valores indicados son los fallbacks de `node_runtime_config.h`; menuconfig
puede guardarlos de forma diferente.

| Opción (`CONFIG_CISTABLE_*`) | Fallback | Efecto |
|---|---:|---|
| `PINOUT_CONFIRMED` | `0` | Debe activarse tras revisar el cableado; de lo contrario `app_main()` se detiene antes de iniciar periféricos. |
| `GPIO_IMU_MOSI`, `GPIO_IMU_MISO`, `GPIO_IMU_SCLK`, `GPIO_IMU_CS`, `GPIO_IMU_HINT`, `GPIO_IMU_RST` | 33, 25, 26, 32, 22, 23 | Asigna las señales de la BNO08x en SPI2. |
| `GPIO_SD_MOSI`, `GPIO_SD_MISO`, `GPIO_SD_SCLK`, `GPIO_SD_CS` | 12, 13, 14, 19 | Asigna microSD en SPI3; la validación solo exige estos pines cuando SD está activa. |
| `GPIO_RS485_TX`, `GPIO_RS485_RX`, `GPIO_WATER_RELAY` | 17, 18, 4 | Señales UART y salida del relé, comprobadas en modo de agua real. |
| `IMU_SPI_HZ` | 3 000 000 Hz | Reloj SPI de la IMU. |
| `SLAVE_IMU_REPORT_MS`, `SLAVE_IMU_POLL_MS`, `SLAVE_IMU_MAX_AGE_MS` | 10, 5, 500 ms | Frecuencia solicitada al sensor, periodo de sondeo y antigüedad máxima para considerar la lectura vigente. |
| `SLAVE_ESPNOW_MS`, `RADIO_CHANNEL` | 20 ms, canal 1 | Periodo de envío de muestras y canal compartido con el Master. |
| `WATER_MODE` | `3` | `0`: sin nivel; `1`: nivel de prueba fijo; `2`: Modbus real; `3`: tanque lleno supuesto. Modos 1 y 3 se marcan simulados. |
| `WATER_FULL_CENTI`, `WATER_FIXED_CENTI` | 12000, 12000 | Escala de tanque lleno y lectura fija de prueba, expresadas en centésimas y convertidas a `float` dividiendo por 100. |
| `WATER_POLL_MS` | 1000 ms | Pausa entre lecturas de agua/modo simulado. |
| `WATER_UART_PORT`, `WATER_BAUD`, `WATER_PARITY`, `WATER_STOP_BITS` | UART2, 9600, sin paridad, 1 | Configura la interfaz serie para Modbus. |
| `MODBUS_ADDRESS`, `MODBUS_FUNCTION`, `MODBUS_REGISTER`, `MODBUS_TIMEOUT_MS` | 1, 3, `0x0004`, 120 ms | Dirección, función de lectura, registro y tiempo límite de respuesta. El Slave solicita un registro de 16 bits. |
| `RELAY_ACTIVE`, `RELAY_ACTIVE_LEVEL`, `WATER_ON_MS`, `WATER_OFF_MS`, `WATER_WARMUP_MS` | habilitado, alto, 5000, 60000, 0 ms | Habilitación, polaridad y ciclo de alimentación del sensor; `WATER_OFF_MS=0` evita el ciclo de apagado. |
| `SD_ACTIVE`, `SD_SPI_KHZ`, `SD_QUEUE_LENGTH`, `SD_FLUSH_MS`, `SD_RETRY_MS` | deshabilitada, 4000 kHz, 128, 1000, 5000 ms | Habilitación y velocidad SD, capacidad de cola, sincronización periódica y espera para reintentar montaje/escritura. |
| `AUX_ACTIVE`, `AUX_SSID`, `AUX_PASSWORD`, `AUX_PORT`, `AUX_REPORT_MS` | habilitada, configurables, 5000, 2000 ms | Habilita el cliente auxiliar, define credenciales, puerto UDP y periodo de reporte. La IP de destino está fijada en `192.168.4.1`. |
| `PEER_MAC` | cadena vacía | MAC STA del Master; debe ser válida y unicast para que el nodo arranque. |

Los límites permitidos y las dependencias entre opciones se validan en
`node_runtime_config.h` y `board_pin_validation.h`. Si se modifica un periodo
de reporte o una antigüedad máxima, cambia la frecuencia de muestreo o la
ventana durante la que el firmware acepta datos como actuales. La capacidad
de la cola SD cambia cuántos registros pueden esperar a que la tarjeta vuelva
a estar disponible; una cola llena provoca descartes contabilizados.

## Secuencia de arranque

1. `app_main()` imprime la MAC STA y valida la MAC del Master, la confirmación
   del pinout, los GPIO y el modo de agua. Si alguno falla, registra el error
   y retorna sin iniciar periféricos.
2. Inicializa NVS, UART2 si se eligió el modo Modbus, semáforos y mutexes.
   Si la SD está activa, solicita al registrador que monte la tarjeta en
   `/sdcard` y abra una sesión.
3. Inicializa el nivel supuesto/de prueba cuando corresponda, la BNO08x y
   ESP-NOW. Configura el relé solo para el modo real habilitado.
4. Crea `sensor_task`, `rs485_task` (excepto modo 0) y `esp_now_task`, y luego
   intenta iniciar el cliente auxiliar. Un error de la red auxiliar se registra,
   pero no cancela las tareas principales.

## `main.cpp`

### Tipos y estado global

#### `IMUState`

Estado compartido de la única IMU trasera:

| Campo | Tipo / inicialización | Significado |
|---|---|---|
| `roll`, `pitch`, `yaw` | `float`, `NAN` | Ángulos en grados del reporte de orientación. |
| `ax`, `ay`, `az` | `float`, `NAN` | Aceleración lineal en m/s². `ay` se comparte como aceleración lateral. |
| `orientation_us`, `acceleration_us` | `int64_t`, `0` | Tiempos monotónicos de las últimas lecturas de cada reporte, en microsegundos. |
| `initialized`, `valid` | `bool`, `false` | Indica inicialización del driver y validez actual conjunta de orientación/aceleración. |
| `last_update_us` | `int64_t`, `0` | Instante monotónico en el que se actualizó por última vez algún reporte. |

#### `TankModel`

Enumeración privada `uint8_t`: `Solid` indica respuesta de tanque sólido;
`Pendulum` indica el modelo de péndulo activo según el nivel. `tank_model`
empieza en `Solid`; `model_for_level()` decide transiciones usando los
umbrales configurados.

#### Variables globales de `main.cpp`

| Símbolo | Tipo / inicialización | Uso |
|---|---|---|
| `TAG`, `SD_CAL_TAG` | `const char*`, `"TANQUE"` y `"SD_CAL"` | Etiquetas de los mensajes de log. |
| `CABIN_MAC` | `uint8_t[ESP_NOW_ETH_ALEN]`, ceros | MAC unicast del Master, obtenida de `NODE_MASTER_MAC_TEXT`. |
| `tarjeta_sd` | `sdmmc_card_t*`, `nullptr` | Descriptor de la tarjeta montada. |
| `sd_montada` | `bool`, `false` | Estado del montaje FAT/SD. |
| `s_spi3_sd_mutex` | `SemaphoreHandle_t`, `nullptr` | Serializa montaje y desmontaje del bus SPI3. |
| `s_espnow_tx_ready_sem` | `SemaphoreHandle_t`, `nullptr` | Permite un solo envío ESP-NOW pendiente. |
| `imu1`, `imu_state` | `BNO08x*` nulo y `IMUState` inicializado | Driver y estado actual de la IMU. |
| `state_mux` | `portMUX_TYPE` estático | Protege las copias breves del estado compartido; no debe mantenerse mientras se llaman getters del driver. |
| `water_level` | `float`, `NAN` | Último nivel observado o simulado. |
| `water_last_valid_us` | `int64_t`, `0` | Tiempo monotónico de la última lectura de agua válida. |
| `water_relay_on`, `rs485_valid` | `bool`, `false` | Estado lógico del relé y validez de la lectura de agua/RS-485. |
| `full_tank_value` | `float`, `FULL_TANK_VALUE` | Escala del nivel de tanque lleno. |
| `pendulum_upper_value` | `float`, 75 % de lleno | Umbral superior para salir del modelo péndulo. La configuración de red puede cambiar el porcentaje. |
| `empty_tank_value` | `float`, 10 % de lleno | Umbral de nivel bajo para habilitar el modelo péndulo; puede cambiar con la configuración de red. |
| `slosh_disable_low_pct` | `float`, `5.0` | Porcentaje inferior para desactivar péndulo al bajar el nivel; se actualiza con la configuración recibida. |
| `slosh_disable_low_value` | `float`, 5 % de lleno | Umbral inferior absoluto derivado de `full_tank_value`. |
| `s_config_valid` | `bool`, `false` | Pasa a verdadero después de aceptar configuración de tanque. |
| `s_ap_send_sem`, `s_ap_data_ready_sem` | `SemaphoreHandle_t`, `nullptr` | Semáforos compartidos con el cliente auxiliar. `s_ap_send_sem` se asigna al mismo semáforo binario que `s_ap_data_ready_sem`. |
| `s_spi2_mutex`, `s_uart2_mutex` | `SemaphoreHandle_t`, `nullptr` | Serializan operaciones del driver BNO08x y UART Modbus, respectivamente. |

### Macros de `main.cpp`

Las macros de configuración se expanden durante la compilación. Cambiar una
opción de menuconfig altera el valor efectivo sin cambiar estas definiciones.

| Macro | Fuente / significado |
|---|---|
| `WATER_SENSOR_TEST_MODE` | Verdadero en `NODE_WATER_MODE == 1`. |
| `WATER_SENSOR_TEST_LEVEL` | `NODE_WATER_TEST_LEVEL`, lectura fija elegida para modo de prueba. |
| `WATER_FIXED_FULL` | Verdadero en modo 3; usa la escala de lleno y marca el dato como supuesto. |
| `WATER_IS_SIMULATED` | Verdadero en modos 1 o 3; gobierna las banderas de simulación. |
| `BNO_SPI_HOST` | `SPI2_HOST`, bus de la IMU. |
| `PIN_SPI_MOSI`, `PIN_SPI_MISO`, `PIN_SPI_SCK`, `PIN_IMU1_CS`, `PIN_IMU1_HINT`, `PIN_IMU1_RST` | Casts a `gpio_num_t` de `NODE_IMU_*`; señales de IMU. |
| `SPI_CLOCK_SPEED_HZ` | `CONFIG_CISTABLE_IMU_SPI_HZ`, velocidad SPI de IMU en Hz. |
| `RS485_UART`, `PIN_RS485_TX`, `PIN_RS485_RX`, `RS485_BAUD_RATE` | UART y GPIO/baudios serie configurados para Modbus. |
| `MODBUS_SLAVE_ADDRESS`, `MODBUS_LEVEL_REGISTER` | Dirección y registro de agua tomados de Kconfig. |
| `SENSOR_RELAY_GPIO`, `RELAY_ACTIVE_LEVEL` | GPIO del relé y nivel lógico que lo enciende. |
| `SENSOR_ON_TIME_MS`, `SENSOR_OFF_TIME_MS`, `MODBUS_POLL_PERIOD_MS` | Ventana encendida, pausa apagada y periodo de sondeo del sensor. |
| `FULL_TANK_VALUE` | Conversión de `WATER_FULL_CENTI` a unidades de nivel dividiendo entre 100. |
| `PENDULUM_UPPER_VALUE`, `EMPTY_TANK_VALUE` | Valores derivados del 75 % y 10 % de lleno; los porcentajes pueden ser reemplazados por configuración de red. |
| `REPORT_INTERVAL_US` | Periodo solicitado a los reportes BNO08x, en microsegundos. |
| `ESPNOW_SEND_INTERVAL_MS`, `ESPNOW_CHANNEL` | Intervalo de envío y canal ESP-NOW. |
| `SD_SPI_HOST`, `PIN_SD_MISO`, `PIN_SD_MOSI`, `PIN_SD_SCLK`, `PIN_SD_CS` | SPI3 y GPIO de microSD configurados. |
| `SD_MOUNT_POINT`, `SD_FREQ_KHZ` | Ruta FAT `/sdcard` y velocidad SPI en kHz. |
| `ESPNOW_RETRY_DELAY_US` | `100000` µs: espera después de que ESP-NOW no acepta un envío. |
| `ESPNOW_ERROR_LOG_INTERVAL_US` | `1000000` µs: limita la frecuencia de logs de errores de envío. |

### Funciones de `main.cpp`

Las funciones `static` son privadas a este archivo salvo que se indique lo
contrario. Las tareas FreeRTOS ejecutan indefinidamente y no retornan durante
la operación normal.

| Función | Parámetros | Retorno | Uso y efectos |
|---|---|---|---|
| `montar_sd()` | Ninguno. | `esp_err_t` | Callback de montaje para el registrador. Toma `s_spi3_sd_mutex` hasta 1 s, inicializa SPI3 y monta FAT en `/sdcard`; desactiva el formateo automático. Devuelve error si el mutex, bus, GPIO o montaje falla. |
| `desmontar_sd()` | Ninguno. | `void` | Callback del registrador; toma el mutex, desmonta si estaba montada, libera SPI3 y limpia `tarjeta_sd`/`sd_montada`. |
| `master_telemetry_recv_callback(info, data, data_len)` | Metadatos de recepción ESP-NOW, bytes recibidos y longitud. | `void` | Reenvía al registrador el origen, la MAC autorizada del Master y el payload para validar/encolar telemetría. |
| `provide_network_status(status)` | Puntero a `network_status_payload_t`. | `void` | Proveedor del estado UDP auxiliar. Rellena roll, pitch, aceleración lateral, nivel y banderas de salud bajo `state_mux`; agrega la bandera SD después de consultar el registrador. Ignora `nullptr`. |
| `esp_now_send_callback(info, status)` | Metadatos de envío y resultado radio ESP-NOW. | `void` | Notifica resultado al registrador, libera el semáforo de TX y cuenta callbacks con `sent_count` (estático local, inicial 0); `last_failure_log_us` (estático local, inicial 0) limita logs de fallo a uno por segundo. Informa cuando un callback exitoso coincide con un múltiplo de 20. |
| `modbus_crc16(data, length)` | Buffer y número de bytes. | `uint16_t` | Calcula CRC-16/Modbus (inicial `0xffff`, polinomio reflejado `0xa001`) para petición y respuesta. |
| `record_water(now, reading, valid, error)` | Tiempo monotónico, lectura, validez y código de error. | `void` | Construye `recording::WaterSample` con última lectura válida, estado del relé y marcas simulada/lleno; lo entrega a `sd_recorder_water()`. |
| `set_sensor_relay(enabled)` | Booleano de encendido solicitado. | `void` | En modo 2 con relé habilitado escribe el GPIO según polaridad; actualiza `water_relay_on`, registra un evento de agua con error 8 y escribe un log. |
| `initialize_sensor_relay()` | Ninguno. | `void` | Solo en modo 2 con relé activo configura el GPIO como salida, lo lleva primero a nivel inactivo y llama a `set_sensor_relay(false)`. |
| `model_for_level(level, previous)` | Nivel actual y estado previo `TankModel`. | `TankModel` | Selecciona sólido o péndulo. Péndulo se activa entre umbral bajo/umbral superior; se desactiva al llegar al límite inferior configurado o al superar el superior. |
| `network_apply_tank_config(config)` | Puntero a `network_tank_config_payload_t`. | `void` (`extern "C"`) | Valida versión, campos finitos, dimensiones positivas y umbrales coherentes. Si es válida, aplica escala de lleno y porcentajes del modelo, marca configuración válida y recalcula modo. No devuelve estado; descarta y registra configuraciones inválidas. Aunque valida dimensiones y parámetros físicos del payload, aquí solo aplica la escala y los umbrales usados por `model_for_level()`. |
| `read_modbus_level(level, error)` | Referencia de salida `float` y referencia de salida `uint8_t`. | `bool` | Bloquea UART hasta 200 ms, vacía RX, solicita un registro y valida tamaño, dirección, función, cantidad de bytes y CRC antes de escribir el nivel. En fallo retorna `false` y establece códigos: 1 mutex ausente, 2 timeout de mutex, 3 error de envío, 4 respuesta incompleta, 5 cabecera/longitud inválida, 6 CRC incorrecto. |
| `record_rear(state, now, reports)` | Snapshot `IMUState`, tiempo monotónico y máscara de reportes nuevos (`0x01`: orientación, `0x02`: aceleración). | `void` | Forma `recording::RearSample`; marca orientación/aceleración válidas solo si tienen timestamp reciente y valores finitos; encola mediante `sd_recorder_rear()`. |
| `update_imu(imu, state)` | Puntero BNO08x y referencia al estado que se actualiza. | `void` | Copia el estado protegido, adquiere mutex SPI2, consulta reportes nuevos sin sección crítica, actualiza timestamps/validez y guarda el resultado. Registra una muestra cuando hubo datos nuevos; retorna sin cambios si driver no está listo o no puede tomar mutex. |
| `sensor_task(arg)` | Argumento FreeRTOS no utilizado. | `void` | Sondea IMU cada `SLAVE_IMU_POLL_MS`, registra heartbeat cada segundo y despierta el semáforo de datos cuando el estado es válido. |
| `rs485_task(arg)` | Argumento FreeRTOS no utilizado. | `void` | En modos simulados publica nivel fijo y repite según `WATER_POLL_MS`. En modo real controla el ciclo del relé, espera estabilización, lee Modbus durante la ventana encendida, actualiza validez/modelo, registra las lecturas y notifica nuevos datos. |
| `esp_now_task(arg)` | Argumento FreeRTOS no utilizado. | `void` | Crea y envía `RearSensorPayload` periódico con boot ID aleatorio, secuencia creciente, timestamps, muestras y banderas; solo permite un TX pendiente, cuenta omisiones y reintenta tras error de encolado. |
| `initialize_imu(imu, config, name)` | Referencia a puntero BNO08x, configuración del driver y etiqueta de log. | `bool` | Reserva el driver, lo inicializa y habilita reportes de orientación `rv_game` y aceleración lineal a `REPORT_INTERVAL_US`. Retorna verdadero solo si ambos reportes quedan habilitados. |
| `initialize_esp_now()` | Ninguno. | `void` | Inicializa netif/eventos/Wi-Fi en modo estación, fija canal, inicia ESP-NOW, registra callbacks y agrega al Master como peer sin cifrado. `ESP_ERROR_CHECK` detiene ante errores de inicialización. |
| `app_main()` | Ninguno. | `void` | Punto de entrada ESP-IDF. Valida MAC/pinout, inicializa NVS/UART/SD/IMU/ESP-NOW, crea sincronización y tareas y arranca red auxiliar. Ante errores de configuración o recursos críticos retorna sin continuar. |

### Banderas del payload de sensores

`esp_now_task()` construye el `TankPayload` embebido en `RearSensorPayload`.
`sensor_status_flags` combina:

| Símbolo | Bit | Significado |
|---|---:|---|
| `STATUS_IMU1_OK` | 0 (`0x01`) | Orientación y aceleración IMU inicializadas, finitas y vigentes. |
| `STATUS_RS485_OK` | 1 (`0x02`) | Nivel actual válido; también puede estar activo para niveles simulados. |
| `STATUS_WATER_SIMULATED` | 2 (`0x04`) | Nivel de prueba o nivel lleno supuesto. |
| `STATUS_WATER_FIXED_FULL` | 3 (`0x08`) | El nivel corresponde al tanque lleno supuesto del modo 3. |

## `network_client.c`

El cliente auxiliar comparte la interfaz Wi-Fi en modo estación ya inicializada
por `initialize_esp_now()`. Escanea el canal configurado durante hasta
`AP_SEARCH_TIMEOUT_MS` (10 s), intenta asociarse al SSID configurado, envía
datagramas al servidor `192.168.4.1:<AUX_PORT>` y escucha comandos UDP en ese
puerto. El servidor no está implementado en este proyecto. La falta de AP no
afecta ESP-NOW.

### Estado global del cliente

| Símbolo | Tipo / inicialización | Uso |
|---|---|---|
| `TAG` | `const char*`, `"SLAVE_NET"` | Etiqueta de logs. |
| `s_node_id` | `uint8_t`, cero-inicializado | Identificador del nodo incluido en el estado UDP. |
| `s_provider` | `network_status_provider_t`, nulo inicialmente | Callback que completa los datos de estado; se establece al iniciar. |
| `s_connected` | `bool`, `false` | Indica que se solicitó asociación al AP; la IP se rastrea por separado. |
| `s_reporting_enabled` | `bool`, `true` | Habilita reportes UDP; se puede pausar por comando o configuración. |
| `s_report_interval_ms` | `uint32_t`, `DEFAULT_REPORT_INTERVAL_MS` | Intervalo de reporte, modificable por comando y menú. |
| `s_got_ip` | `bool`, `false` | Indica que se recibió `IP_EVENT_STA_GOT_IP`. |
| `s_udp_sent_count` | `uint32_t`, `0` | Contador de datagramas enviados correctamente. |
| `s_scan_done`, `s_scan_running` | `volatile bool`, `false` | Estado del escaneo actualizado por callback Wi-Fi y consultado por la tarea. |
| `s_ap_data_ready_sem` | `SemaphoreHandle_t` externo | Semáforo definido por `main.cpp`; despierta reportes ante nuevos datos. |

### Funciones

| Función | Parámetros | Retorno | Uso y efectos |
|---|---|---|---|
| `connect_to_ap_from_scan()` | Ninguno. | `bool` | Lee hasta 16 resultados del escaneo y busca `AP_WIFI_SSID`. Si lo encuentra, instala SSID/clave, inicia DHCP e intenta asociar. `true` significa que encontró el SSID, no que ya tenga IP; `false` si no aparece. |
| `network_event_handler(arg, base, event_id, event_data)` | Contexto del evento ESP, base, ID y datos del evento. | `void` | Marca IP obtenida o escaneo terminado; registra el evento de asociación. |
| `apply_command(packet, length)` | Datagram y longitud. | `void` | Rechaza paquetes cortos o payloads >64 bytes y aplica comandos validados previamente por `network_packet_validate()`: velocidad de reporte, habilitar/deshabilitar reportes, deep sleep de 10/15/20 s o configuración de tanque. El comando sleep detiene Wi-Fi y reinicia el nodo al despertar. |
| `network_task(arg)` | Argumento FreeRTOS no utilizado. | `void` | Gestiona el escaneo inicial, sockets UDP TX/RX, procesa comandos no bloqueantes y emite estados cuando hay AP, IP y reportes habilitados. Mantiene `s_last_report_us`, timestamp estático local inicializado a 0, para espaciar reportes. El reporte usa el proveedor de estado y `network_packet_encode()`. |
| `network_client_start(node_id, provider)` | ID del nodo y callback proveedor de estado. | `esp_err_t` | Si AUX está desactivado, desactiva reportes y retorna `ESP_OK`. Rechaza credenciales inválidas o callback nulo (`ESP_ERR_INVALID_ARG`); en otro caso registra eventos, fija estación/canal e inicia `network_task()`. Retorna `ESP_ERR_NO_MEM` si no puede crearla. Requiere que netif y Wi-Fi ya estén inicializados. |

Los comandos y estructuras de datagrama se declaran en
[`../../shared/network_protocol.h`](../../shared/network_protocol.h). El formato
incluye encabezado, comando, longitud, payload y CRC-8 XOR.

## `node_board.h`

Este encabezado redefine cualquier macro `NODE_*` previa para que el valor
efectivo proceda de `CONFIG_CISTABLE_*`:

| Macro | Configuración asociada |
|---|---|
| `NODE_PINOUT_CONFIRMED` | `CONFIG_CISTABLE_PINOUT_CONFIRMED` |
| `NODE_IMU_MOSI`, `NODE_IMU_MISO`, `NODE_IMU_SCLK`, `NODE_IMU_CS`, `NODE_IMU_HINT`, `NODE_IMU_RST` | GPIO de IMU. |
| `NODE_SD_MOSI`, `NODE_SD_MISO`, `NODE_SD_SCLK`, `NODE_SD_CS` | GPIO de microSD. |
| `NODE_RS485_TX`, `NODE_RS485_RX`, `NODE_WATER_RELAY` | UART RS-485 y relé. |
| `NODE_MASTER_MAC_TEXT` | MAC configurada para el Master. |
| `NODE_WATER_MODE`, `NODE_WATER_TEST_LEVEL`, `NODE_WATER_RELAY_ENABLED`, `NODE_SD_ENABLED` | Modo/valor de agua, relé habilitado y registrador SD habilitado. `NODE_WATER_TEST_LEVEL` convierte centésimas a unidades dividiendo por 100. |

`node_pinout_valid()` no recibe argumentos y devuelve `bool`. Comprueba que
el pinout haya sido confirmado, que los pines requeridos sean válidos y no
conflictivos, que el modo de agua esté en el rango 0–3 y, en modo 2, que los
GPIO UART/relé también sean válidos y no colisionen con los de IMU/SD. Los
pines SD se consideran opcionales cuando `NODE_SD_ENABLED` es falso. La
validación de GPIO base se delega a `node_pins_valid()` en
`board_pin_validation.h`.

## `sd_recorder.cpp` y `sd_recorder.h`

El registrador acepta eventos desde callbacks y tareas con espera cero. Su
cola es limitada; la tarea de prioridad 1 es la única que monta/desmonta y
escribe la sesión. Al llenarse la cola se incrementa el contador de descarte
correspondiente. Los datos se pasan a `recording::Session` de
[`../shared/recording_session.h`](../../shared/recording_session.h).

### Estado interno

Los nombres están dentro de un namespace anónimo, por lo que solo existen en
esta unidad de traducción:

| Símbolo | Inicialización | Uso |
|---|---|---|
| `kQueueLength` | `CONFIG_CISTABLE_SD_QUEUE_LENGTH` | Capacidad de la cola de registros. |
| `kFlushIntervalUs` | `CONFIG_CISTABLE_SD_FLUSH_MS * 1000` | Periodo máximo entre sincronizaciones periódicas, en microsegundos. |
| `kRetryIntervalUs` | `CONFIG_CISTABLE_SD_RETRY_MS * 1000` | Espera entre intentos de recuperación de SD. |
| `TAG` | `"SD_RECORDER"` | Etiqueta de log. |
| `queue` | Nulo por inicialización estática | Cola FreeRTOS de `recording::Record`. |
| `ready` | `false` por inicialización estática | Indica que el montaje y la sesión están listos para escribir. Se accede atómicamente. |
| `counters` | `recording::SystemSample{}` | Acumula descartes, errores de montaje/escritura, paquetes y resultados TX. |
| `mount_card`, `unmount_card` | Punteros a función nulos | Callbacks suministrados por `sd_recorder_start()`. |

### Funciones internas

| Función | Parámetros | Retorno | Uso |
|---|---|---|---|
| `increment(value)` | Referencia a contador `uint32_t`. | `void` | Suma 1 usando operación atómica relajada. |
| `get(value)` | Referencia constante a contador `uint32_t`. | `uint32_t` | Lee el contador con operación atómica relajada. |
| `submit(record)` | Registro constante. | `void` | No hace nada si SD está desactivada; en otro caso encola sin espera. Si no puede encolar, incrementa descartes según tipo; actualiza el máximo de uso de cola si se insertó. |
| `snapshot()` | Ninguno. | `recording::SystemSample` | Toma memoria libre/mínima, ocupación de cola y snapshot de contadores para la fila de sistema. Usa el macro local `READ_COUNTER(field)` para copiar atómicamente cada contador al resultado; luego lo desdefine. |
| `logger_task(arg)` | Argumento FreeRTOS no utilizado. | `void` | Reintenta montaje, abre sesión con metadatos de arranque, consume y anexa registros, genera filas de sistema y sincroniza. En error cierra sesión, desmonta y programa reintento sin bloquear productores. |

### API declarada en `sd_recorder.h`

| Función | Parámetros | Retorno | Uso y efectos |
|---|---|---|---|
| `sd_recorder_start(mount_card, unmount_card)` | Callback de montaje (`esp_err_t(void)`) y callback de desmontaje (`void(void)`). | `esp_err_t` | Si SD está desactivada retorna `ESP_OK`. Rechaza inicialización repetida o callbacks nulos (`ESP_ERR_INVALID_STATE`), crea cola y tarea; devuelve `ESP_ERR_NO_MEM` si no puede reservarlos. |
| `sd_recorder_ready()` | Ninguno. | `bool` | Lectura atómica de `ready`; verdadero tras montar y abrir sesión correctamente. |
| `sd_recorder_receive(source_mac, expected_mac, data, length)` | MAC origen, MAC esperada, bytes y longitud. | `void` | Rechaza MAC ajena; luego decodifica `DiagnosticPayload`, `CalibrationPayload` o el payload antiguo `MasterTelemetryPayload` (incluido su magic). Cuenta paquetes ajenos/inválidos y encola los válidos. |
| `sd_recorder_rear(read_us, sample)` | Tiempo monotónico de lectura y `recording::RearSample`. | `void` | Copia muestra trasera en `Record::Rear` y la somete a la cola. |
| `sd_recorder_water(read_us, sample)` | Tiempo monotónico de lectura y `recording::WaterSample`. | `void` | Copia muestra de agua en `Record::Water` y la somete a la cola. |
| `sd_recorder_tx_result(success)` | Resultado booleano del envío. | `void` | Incrementa `tx_success` o `tx_failure`. |
| `sd_recorder_tx_skipped()` | Ninguno. | `void` | Incrementa `tx_skipped` cuando no se encola una muestra ESP-NOW. |

## Tipos externos usados por el directorio

Estos tipos se definen en encabezados compartidos y no se vuelven a declarar
en `main/`:

- `RearSensorPayload` encapsula `TankPayload`, ID de arranque, secuencia y
  timestamps para ESP-NOW; sus tamaños y banderas se mantienen en
  `firmware/shared/rear_sensor_payload.h`.
- `network_status_payload_t` es el snapshot de telemetría auxiliar; el
  proveedor Slave rellena IMU, nivel y banderas, mientras campos ajenos al
  Slave conservan su inicialización por el llamador.
- `network_tank_config_payload_t` trae versión, dimensiones/propiedades físicas
  y umbrales. El Slave valida la configuración y aplica su escala/umbrales de
  cambio de modelo; el cálculo LTR corresponde al Master.
- `recording::RearSample`, `WaterSample`, `SystemSample`, `Record` y `Session`
  modelan muestras, contadores y escritura CSV de la SD.
