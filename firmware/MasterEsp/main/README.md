# Aplicación principal de MasterEsp

Este directorio contiene `main.c`, punto de entrada y coordinador del nodo de
cabina. El Master adquiere IMU y GPS locales, recibe la muestra del Slave,
valida la vigencia de las entradas, calcula riesgos y telemetría, actualiza la
pantalla y devuelve al Slave los mensajes de diagnóstico y calibración.

El proyecto usa ESP-IDF **5.5.2** y ESP32-S3. Las opciones de compilación y sus
valores predeterminados están en [`Kconfig.projbuild`](Kconfig.projbuild) y
[`../sdkconfig.defaults`](../sdkconfig.defaults). La configuración guardada
en `sdkconfig` puede reemplazar los valores predeterminados; no editar archivos
generados para cambiar un ajuste.

## Flujo de inicio y ejecución

`app_main()` valida la MAC fija opcional del Slave, carga el perfil del
vehículo desde NVS o menuconfig y comprueba el pinout. Si alguna validación
falla, informa el error y no inicia los periféricos. Luego crea los mutex y
semáforos, inicia el monitor serial y el bus SPI2 compartido, inicia el módulo
GPS y crea las tareas. Las tareas de IMU, ESP-NOW y pantalla pueden inicializar
sus periféricos de forma diferida; IMU y radio reintentan cada 5 s.

`sensor_task()` reúne las tramas ESP-NOW y las muestras de IMU/GPS, ejecuta el
tare de cada nodo, fusiona velocidad GPS/IMU, calcula la telemetría y programa
los mensajes de salida. Se ejecuta cada 10 ms por defecto. El Master acepta
`RearSensorPayload` v1 de 65 bytes y, para compatibilidad limitada, el
`TankPayload` antiguo de 17 bytes; los paquetes repetidos o fuera de orden no
cuentan como muestras nuevas. Devuelve `DiagnosticPayload` v1 de 250 bytes y
`CalibrationPayload` de 76 bytes. La cadencia predeterminada del diagnóstico
es 100 ms y la de calibración aproximadamente 1 s. El Slave debe usar los
mismos formatos y tamaños.

`gui_task()` obtiene snapshots y actualiza la interfaz cada 100 ms por defecto.
La tasa no cambia el cálculo LTR. El cliente auxiliar Wi-Fi/UDP se inicia
después de ESP-NOW; no es necesario para el cálculo ni para el enlace ESP-NOW.

## Funciones de `main.c`

Las funciones marcadas `static` son privadas de esta unidad de compilación.
Las tareas FreeRTOS reciben `void *arg`, que no se usa en estas tareas.

| Función | Parámetros y retorno | Uso |
|---|---|---|
| `app_main()` | Sin parámetros; `void`. | Punto de entrada ESP-IDF. Valida MAC/perfil/pinout, inicializa servicios y crea las tareas. |
| `get_telemetry_speed(gps, speed_kmh)` | `gps`: snapshot o `NULL`; `speed_kmh`: salida. Devuelve `bool`. | Devuelve la velocidad mostrada solo si el snapshot y la validación GPS la permiten; si no, escribe `NAN`. |
| `provide_network_status(status)` | Puntero de salida a `network_status_payload_t`; `void`. | Callback del cliente auxiliar. Copia estado de riesgo y sensores bajo mutex; si no puede obtener el mutex en 10 ms, retorna sin bloquear el cálculo. |
| `tank_profile_error(config)` | Configuración de tanque recibida; devuelve `const char *` con el primer error, o `NULL` si es válida. | Comprueba versión, rangos, geometría, niveles y coherencia de parámetros antes de aplicarla. |
| `apply_tank_config_locked(config)` | Configuración ya validada; `void`. | Copia el perfil y reinicia estados dependientes del modelo. Solo debe llamarse con `s_data_mutex` adquirido cuando las tareas ya corren. |
| `network_apply_tank_config(config)` | Configuración recibida por red; `void`. | Valida y aplica el perfil bajo mutex. Rechaza datos inválidos o falta de mutex y conserva el perfil anterior. |
| `vehicle_storage_init()` | Sin parámetros; devuelve `bool`. | Inicializa NVS una vez para guardar/restaurar la selección de vehículo. |
| `load_vehicle_selection(model)` | Puntero de salida `uint8_t`; devuelve `bool`. | Lee namespace `cistable`, clave `vehicle`; `0` es pequeño y `1` grande. `false` significa sin dato utilizable. |
| `save_vehicle_selection(model)` | Identificador `uint8_t`; devuelve `bool`. | Persiste en NVS la selección válida. No vuelve a escribir el mismo modelo. |
| `apply_local_vehicle_profile(model, persist)` | `model`: `0` pequeño o `1` grande; `persist`: guardar selección; devuelve `bool`. | Valida medidas y vehículo detenido, aplica el perfil completo y opcionalmente lo guarda. |
| `telemetry_select_vehicle_profile(model)` | Identificador `unsigned`; devuelve `bool`. | Interfaz pública usada por la selección BOOT/LCD; aplica y persiste el perfil. |
| `telemetry_vehicle_profile()` | Sin parámetros; devuelve `unsigned`. | Lee el perfil aplicado de forma protegida por mutex. |
| `initialize_local_tank_profile()` | Sin parámetros; devuelve `bool`. | Intenta restaurar NVS; si no hay perfil utilizable, usa el modelo inicial de menuconfig. |
| `network_init_task(arg)` | Argumento FreeRTOS no usado; `void`. | Espera a ESP-NOW e intenta iniciar el cliente auxiliar hasta que lo consigue. |
| `telemetry_tare_sensors()` | Sin parámetros; `void`. | Reinicia las ventanas de tare frontal y trasera si el GPS no indica movimiento; invalida temporalmente el riesgo y reinicia el estimador de peralte/oleaje. |
| `calibrate_front_mounting_offset(sample, gps_valid, gps_speed)` | Snapshot de IMU, validez y velocidad GPS; `void`. | Acumula muestras frontales nuevas, vigentes y estables; al completar la ventana aplica offsets de roll/pitch. |
| `calibrate_rear_mounting_offset(sample, now, gps_valid, gps_speed)` | `TankPayload`, marca `now` en µs y estado GPS; `void`. | Acumula la referencia trasera solo con trama versionada, IMU válida, tiempos vigentes y estabilidad. |
| `calibration_stage(state, fresh)` | Estado de arranque y frescura; devuelve `uint8_t`. | Traduce el estado a esperando, recopilando o listo para diagnóstico/UI. |
| `accept_rear_sample(data, length, received_us)` | Bytes, longitud y tiempo de recepción; devuelve `bool`. | Decodifica la trama versionada o el formato legado; descarta duplicados/fuera de orden y actualiza la muestra trasera. Requiere `s_data_mutex`. |
| `calibration_console_task(arg)` | Argumento FreeRTOS no usado; `void`. | Solo se compila si se habilita la recalibración por consola. Acepta `t` seguido de Enter y llama al tare. |
| `display_init_task(arg)` | Argumento FreeRTOS no usado; `void`. | Espera el retardo LCD configurado, inicia LVGL y marca la pantalla disponible. |
| `imu_init_task(arg)` | Argumento FreeRTOS no usado; `void`. | Inicia la BNO085 frontal y repite cada 5 s si falla. |
| `espnow_init_task(arg)` | Argumento FreeRTOS no usado; `void`. | Inicializa ESP-NOW en el canal configurado, registra el callback de envío y publica la MAC. |
| `master_espnow_send_callback(tx_info, status)` | Información de transmisión y resultado ESP-NOW; `void`. | Libera el semáforo de envío y limita los avisos de error a uno por segundo. |
| `register_slave_peer(mac)` | MAC STA de seis bytes; devuelve `bool`. | Registra el peer unicast sin cifrado en el canal ESP-NOW configurado y conserva su MAC. |
| `clampf_local(value, minimum, maximum)` | Valor y límites `float`; devuelve `float`. | Limita magnitudes físicas al intervalo indicado. |
| `water_liters(level_cm)` | Altura de líquido en cm; devuelve litros. | Calcula el área de un segmento de sección elíptica y la multiplica por el largo del tanque configurado. |
| `imu_reading_fresh(now_us, sample_us)` | Tiempo actual y tiempo de muestra en µs; devuelve `bool`. | Rechaza marcas ausentes, futuras o más antiguas que la vigencia de IMU configurada. |
| `calculate_telemetry(now_us, speed_kmh, speed_valid)` | Tiempo actual, velocidad y bandera de validez; `void`. | Valida sensores, estima llenado/CG y oleaje, calcula LTR estático/dinámico/predicho, riesgo lateral/longitudinal y llena `s_telemetry`. |
| `populate_diagnostic(d, t, gps, now)` | Salida `DiagnosticPayload`, resumen `MasterTelemetryPayload`, snapshot GPS y marca `now` en µs; `void`. | Inicializa y llena los campos de diagnóstico v1 antes de enviarlo o registrarlo. |
| `sensor_task(arg)` | Argumento FreeRTOS no usado; `void`, bucle permanente. | Recibe radio, obtiene snapshots, calibra, fusiona, calcula, prepara y despacha diagnóstico/calibración y datos seriales. |
| `gui_task(arg)` | Argumento FreeRTOS no usado; `void`, bucle permanente. | Copia telemetría protegida y solicita al módulo de pantalla una actualización periódica. |

El detalle de las funciones de cálculo está en las guías de
[LTR](modules/ltr/) y [péndulo](modules/pendulum/); la adquisición GPS/IMU
está en los README de [GPS](modules/gps/) e [IMU](modules/imu/).

## Estado y variables globales importantes

Los valores compartidos entre tareas se protegen con `s_data_mutex`; no leer ni
modificar directamente esos datos desde una tarea nueva sin usar el mismo
mutex.

| Variables | Significado y efecto |
|---|---|
| `s_rear_data`, `s_rear_wire`, `s_rear_source_seen`, `s_rear_timestamped`, `s_last_rx_us` | Muestra trasera decodificada, trama con metadatos/tiempos y estado de secuencia. La muestra heredada de 17 bytes no tiene marcas suficientes para completar el tare trasero. |
| `s_front_imu`, `s_telemetry`, `s_gps_imu_fusion` | Último snapshot frontal, resultados para pantalla/radio y estado de fusión GPS/IMU. |
| `s_front_*_offset_deg`, `s_rear_*_offset_deg`, `s_front_calibration`, `s_rear_calibration`, `s_tare_epoch` | Ceros de montaje, ventanas de estabilidad y contador de recalibración. El tare se aplica una vez completadas las ventanas. |
| `s_imu1_ltr`, `s_imu2_ltr`, `s_water_pendulum_state`, `s_long_pendulum_state`, `s_bank_estimator` | Resultados por IMU y estados dinámicos del fluido/peralte. Se reinician al cambiar perfil o repetir tare. |
| `s_vehicle_track_m`, `s_vehicle_wheelbase_m`, `s_vehicle_mass_kg`, `s_cg_height_*` | Parámetros del vehículo; vía/CG afectan los LTR, wheelbase el análisis longitudinal y masa el modelo dinámico. |
| `s_semi_axis_*`, `s_tank_length_m`, `s_tank_*_cm`, `s_full_tank_value`, `s_liquid_density_kg_m3` | Geometría/escala para convertir lectura del sensor a volumen, porcentaje, masa de agua y centro de gravedad. |
| `s_damping_ratio_lat`, `s_damping_ratio_long`, `s_slosh_*_pct`, `s_water_pendulum_active` | Amortiguamiento e histéresis de activación del modelo de oleaje para llenados parciales. |
| `s_front_tare_complete`, `s_rear_tare_complete`, `s_config_valid`, `s_ltr_degraded`, `s_long_wave_risk` | Banderas de integridad que influyen en la calidad del diagnóstico y en si se permite indicar estado seguro. |
| `s_slave_peer_mac`, `s_expected_slave_mac`, `s_slave_peer_ready`, `s_slave_mac_fixed` | Descubrimiento o filtrado de MAC del Slave y estado del peer ESP-NOW. |
| `s_espnow_ready`, `s_imu_ready`, `s_display_ready`, `s_sd_ready` | Disponibilidad de servicios/periféricos; la pantalla no se actualiza hasta estar lista. |
| `s_diagnostic_boot_id`, `s_diagnostic_sequence`, `s_master_tx_retry_after_us`, `s_last_*_tx_us` | Identificación/orden de paquetes y control de cadencia/reintento. |

## Constantes de compilación y comportamiento

Las macros de `main.c` convierten unidades o reúnen opciones de Kconfig. Cambia
parámetros desde `idf.py menuconfig`, salvo las constantes explícitamente
fijadas en el código. Los ajustes más importantes son:

| Nombre o grupo | Predeterminado/definición | Efecto al modificarlo |
|---|---|---|
| `GRAVITY_M_S2` | 9,80665 m/s² | Escala las fórmulas LTR, aceleración efectiva y dinámica. |
| `VEHICLE_TRACK_M`, `VEHICLE_WHEELBASE_M`, `VEHICLE_GROSS_MASS_KG` | Perfil elegido; modelo pequeño por defecto: 1,60 m, 3,80 m, 5443 kg | La vía y distancia entre ejes escalan LTR lateral/longitudinal; la masa entra en el modelo de oleaje. |
| `CG_HEIGHT_EMPTY_M`, `CG_HEIGHT_FULL_M` | 1,20 / 1,50 m en perfil pequeño | Se interpola según llenado; mayor CG aumenta el LTR calculado. El perfil grande (2,00 m de vía, 4,20 m entre ejes, 8000 kg, CG 1,40/1,80 m) es aproximado y debe sustituirse por medidas reales. |
| `WATER_TANK_SEMI_AXIS_A_M`, `WATER_TANK_SEMI_AXIS_B_M`, `WATER_TANK_LENGTH_M` | Derivados de dimensiones de menú; pequeño: 2,20 × 1,24 × 3,04 m | Definen capacidad, litros y nivel porcentual usando sección elíptica. |
| `WATER_TANK_LENGTH_CM`, `WATER_TANK_WIDTH_CM`, `WATER_TANK_HEIGHT_CM` | Conversión de las dimensiones seleccionadas a cm | Unidades usadas por `water_liters()` y para convertir altura/escala del sensor a volumen. |
| `WATER_LIQUID_DENSITY_KG_M3` | 1000 kg/m³ | Convierte volumen a masa en modelo dinámico. |
| `WATER_SENSOR_FULL_SCALE` | 120,00 (`CONFIG_CISTABLE_WATER_FULL_CENTI=12000`) | Escala completa del sensor; debe concordar entre Master y Slave si se usa lectura real. |
| `WATER_LEVEL_OVERRIDE` | `-1` | `-1` permite la entrada remota; un valor de 0 a 120 reemplaza el nivel para pruebas. |
| `NODE_ASSUME_FULL_TANK` / `s_assume_full_tank` | 1 por defecto en la configuración compartida | Supone llenado al 100%, marca agua simulada y evita que la lectura recibida altere el llenado. Debe desactivarse para usar el nivel del Slave. |
| `DAMPING_RATIO_LAT`, `DAMPING_RATIO_LONG` | 0,070 cada uno | Amortiguamiento del modelo parcial de líquido. No altera el caso de tanque supuesto lleno. |
| `PENDULUM_MIN_WATER_PERCENT`, `s_slosh_disable_low_pct`, `PENDULUM_MAX_WATER_PERCENT` | 10%, 5%, 75% | Umbrales de entrada/salida con histéresis. El péndulo se mantiene inactivo al 100% fijo por defecto. |
| `PENDULUM_LENGTH_M`, `PENDULUM_LONG_LENGTH_M`, `PENDULUM_DAMPING` | 0,50 m, 1,00 m, 0,600 | Parámetros de respaldo si no es válido el modelo geométrico de Trammel. |
| `STATIC_RISK_LTR_THRESHOLD`, `CRITICAL_LTR_THRESHOLD` | 0,350 y 0,800 | Umbrales de precaución/peligro por magnitud LTR. Los perfiles guardados o los ajustes de menuconfig pueden reemplazarlos. |
| `STATIC_RISK_ROLL_THRESHOLD_DEG` | 8° | También puede activar riesgo por inclinación lateral aun sin alcanzar el LTR de aviso. |
| `PITCH_DEADBAND_DEG`, `STATIC_PITCH_RISK_THRESHOLD_DEG` | 10° y 15° | Se resta la zona muerta; con estos defaults el riesgo angular empieza al superar 25° medidos. |
| `PITCH_LTR_WARNING_THRESHOLD` | 0,450 | Umbral de precaución LTR longitudinal, calculado con wheelbase. |
| `ROLL_PREDICTION_HORIZON_S` | 0,500 s | Horizonte de extrapolación con giroscopio; mayor horizonte anticipa antes pero amplifica ruido. |
| `REFERENCE_TURN_RADIUS_M` | 45 m | Radio usado para estimar la velocidad segura asociada al LTR de aviso. |
| `SENSOR_TIMEOUT_US` | 3 000 000 µs | Tiempo sin paquetes del Slave antes de marcarlo fuera de línea. La vigencia individual de cada lectura IMU es distinta (500 ms por defecto). |
| `FRONT_TARE_SAMPLE_COUNT`, `REAR_TARE_SAMPLE_COUNT` | 30 y 15 muestras nuevas | Cantidad mínima que debe reunirse además de la ventana estable. |
| `ESPNOW_CHANNEL` | Canal 1 | Canal compartido por los dos nodos y, si está habilitada, la red Wi-Fi auxiliar. |
| `SLAVE_RX_WAIT_MS` | 10 ms | Espera máxima de cada lectura bloqueante en la cola ESP-NOW. |
| `SENSOR_TASK_PERIOD_MS` | 10 ms | Periodo del bucle de recepción/cálculo; no modifica las ecuaciones. |
| `MASTER_TELEMETRY_INTERVAL_US` | 100 ms | Periodo predeterminado del diagnóstico Master→Slave. |
| `MASTER_ESPNOW_RETRY_DELAY_US`, `MASTER_ESPNOW_ERROR_LOG_INTERVAL_US` | 100 ms, 1 s | Espera tras error de encolado y limitación de frecuencia de logs. |
| `LCD_STARTUP_DELAY_MS` | 2000 ms | Retardo antes de inicializar LCD/LVGL. |
| `DEG_TO_RAD` | π/180 | Convierte ángulos de grados a radianes en el cálculo longitudinal. |

### Parámetros Kconfig relevantes

En **Cisterna LTR** se ajustan el modelo pequeño/grande, geometría, masa,
densidad, sensibilidad, filtros GPS y condiciones de tare. Defaults
importantes de `Kconfig.projbuild`:

| Parámetro | Default | Consecuencia |
|---|---:|---|
| `CONFIG_CISTERNA_CUSTOM_ALERTS` | Desactivado | Se conservan los umbrales finos predeterminados: 0,350/0,800. |
| `CONFIG_CISTERNA_CAL_WINDOW_MS` | 3000 ms | Tiempo continuo estable necesario para tare frontal y trasero. |
| `CONFIG_CISTERNA_CAL_MAX_GAP_MS` | 500 ms | Una pausa mayor entre muestras reinicia la ventana de calibración. |
| `CONFIG_CISTERNA_CAL_ANGLE_MILLIDEG` | 500 (= 0,5°) | Variación angular máxima admitida durante el tare. |
| `CONFIG_CISTERNA_CAL_ACCEL_MM_S2` | 200 (= 0,20 m/s²) | Aceleración máxima para considerar la unidad estable. |
| `CONFIG_CISTERNA_CAL_GYRO_MRAD_S` | 50 (= 0,05 rad/s) | Giro máximo admitido para la IMU frontal durante el tare. |
| `CONFIG_CISTERNA_CAL_MOVING_DECI_KMH` | 10 (= 1 km/h) | Velocidad GPS válida superior impide iniciar/completar referencia. |
| GPS: periodo, edad máxima, desfase RMC/GGA | 1000, 1800, 200 ms | Aceptación temporal de velocidad. |
| GPS: satélites mínimos, HDOP máximo | 4, 4,0 | Criterios de calidad del fix antes de usar la velocidad. |
| GPS: velocidad máxima, salto, tolerancia | 180 km/h, 25 km/h/s, 10 km/h | Filtrado de valores extremos y confirmación de cambios sospechosos. |
| `CONFIG_CISTERNA_SENSOR_TIMEOUT_MS` | 3000 ms | Vigencia de enlace del nodo remoto. |
| `CONFIG_CISTERNA_PREDICTION_MS` | 500 ms | Predicción de roll/pitch con tasa angular. |
| `CONFIG_CISTERNA_REFERENCE_RADIUS_MM` | 45000 mm | Radio de referencia para cálculo de límite de velocidad. |

En **Cistable: hardware y comunicación** se ajustan pines, MAC, canal,
periodos, valores de agua y monitor serial. Por defecto: IMU reporta cada
20 ms, servicio de IMU cada 2 ms, sensor Master cada 10 ms, GUI cada 100 ms,
vigencia IMU 500 ms, LCD inicia tras 2000 ms y ESP-NOW usa canal 1.
La configuración del Slave transmite cada 20 ms; el Master debe tener la
misma MAC/canal según el modo de descubrimiento seleccionado.

## Banderas del cuerpo `TankPayload`

El byte `sensor_status_flags` conserva estos bits en el cuerpo de 17 bytes:

| Máscara | Bandera | Significado |
|---:|---|---|
| `0x01` | `STATUS_IMU2_OK` | IMU remota del Slave válida; en el código Slave se nombra `STATUS_IMU1_OK`. |
| `0x02` | `STATUS_RS485_OK` | Nivel utilizable. También se activa en modos fijos; por sí sola no certifica una lectura RS-485 física. |
| `0x04` | `STATUS_WATER_SIMULATED` | Nivel de prueba o lleno supuesto. |
| `0x08` | `STATUS_WATER_FIXED_FULL` | El Slave informa lleno supuesto; Master usa su escala completa. |

## Tareas y prioridades

| Tarea | Prioridad | Pila | Función |
|---|---:|---:|---|
| `imu_init` | 3 | 4096 | Inicializa/reintenta la BNO085. |
| `display_init` | 2 | 8192 | Espera y arranca LCD/LVGL. |
| `espnow_init` | 3 | 4096 | Inicializa/reintenta radio ESP-NOW. |
| `rollover_sensor` | 5 | 8192 | Recibe, valida, calcula y despacha mensajes. |
| `rollover_gui` | 2 | 4096 | Actualiza interfaz con snapshots de GPS/telemetría. |
| `network_init` | 2 | 4096 | Inicia el servicio auxiliar después de ESP-NOW. |
| `cal_console` | 1 | 4096 | Solo existe con recalibración por consola habilitada. |

Los módulos GPS, IMU y pantalla crean sus propias tareas; sus pilas se
describen en sus respectivos README. Mantener el trabajo de consola fuera de
las secciones críticas y no realizar escrituras lentas dentro de los mutex.

## Archivos C de soporte en `main/`

Además de `main.c`, las funciones públicas de estos archivos son:

| Archivo / función | Parámetros y retorno | Responsabilidad |
|---|---|---|
| [`board_spi_pins.c`](board_spi_pins.c) · `board_shared_spi_init()` | Sin parámetros; devuelve `esp_err_t`. | Crea el mutex SPI2, deja inactivo el CS de LCD e inicializa el bus compartido. Es idempotente tras una inicialización correcta. |
| [`serial_monitor.c`](serial_monitor.c) · `master_serial_format(record, text, capacity)` | Registro, buffer de salida y capacidad; devuelve `bool`. | Decodifica un registro conocido en JSON UTF-8 `@MASTER`; falla si el paquete/capacidad no es válido. Los números no finitos se emiten como `null`. |
| `master_serial_start()` | Sin parámetros; devuelve código ESP-IDF. | Si el monitor está habilitado, crea cola de 32 registros y tarea serial; informa error si no puede crear recursos. |
| `master_serial_ready()` | Sin parámetros; devuelve `bool`. | Indica si se creó la cola del monitor. |
| `master_serial_submit(kind, received_us, data, length)` | Tipo, tiempo, bytes y tamaño; `void`. | Copia sin bloqueo a la cola; los registros deshabilitados se omiten y las colas llenas se contabilizan como descartes. |
| [`network_client.h`](../../shared/network_client.h) · `network_client_start(node_id, provider)` | ID del nodo y callback proveedor de estado; devuelve `esp_err_t`. | Arranca el cliente auxiliar Wi-Fi/UDP; su callback debe llenar el estado solicitado. No reemplaza ESP-NOW. |
| `network_apply_tank_config(config)` | Puntero a `network_tank_config_payload_t`; `void`. | Punto de entrada para aplicar un perfil validado recibido por el servicio auxiliar. |

## Compilar y diagnosticar

Desde `firmware/MasterEsp/`, con el entorno ESP-IDF activado:

```powershell
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py -p COMx flash monitor
```

Antes de habilitar el pinout confirmado, verifica GPIO, cableado, MAC/canal y
que ambos nodos implementen los mismos formatos ESP-NOW. Para depurar:

- Revisar `[DATA]`/`@MASTER` y estados de tare, calidad GPS e IMU.
- `ESP-NOW no disponible`: comprobar canal, alimentación, MAC del Slave y
  formato de la trama de 65 bytes.
- Riesgo desconocido: comprobar tare completado en ambos nodos, vigencia de
  sensores, calidad GPS/agua y validez del perfil.
- GUI gris o sin valores: revisar `imu_local_ok`, `imu_remote_ok`,
  `speed_valid`, `water_ok` y `config_valid`, no solo el color.
- No confundir la prueba por CSV con validación física del modelo o de
  umbrales de seguridad.
