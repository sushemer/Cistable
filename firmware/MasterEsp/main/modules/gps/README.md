# GPS del master

Este módulo reutiliza el parser NMEA, la UART y la validación GPS. `gps_module`
ejecuta la recepción en una tarea y publica una copia coherente de la última muestra.
Los pines y el puerto UART se ajustan en **menuconfig → Cistable: hardware y
comunicación**; baudios y criterios de calidad en **Cisterna LTR → 4. Ajustes
avanzados → GPS y vigencia de lecturas**. `driver/gps_config.h` toma esos valores;
no hay que editarlo para cambiar la configuración. Véase el
[MasterEsp](../../../).

La velocidad GPS solo se utiliza en telemetría cuando RMC y GGA son recientes, válidas y coinciden en época; además, GGA debe reportar fix, al menos cuatro satélites y HDOP dentro del límite configurado. La muestra y la velocidad crudas del GPS no se modifican.

`main.c` combina esa velocidad validada con las muestras nuevas de aceleración lineal de la IMU frontal a través de `gps_imu_fusion.c`. Si la IMU no está disponible o su muestra ya no es reciente, se conserva la velocidad GPS validada sin corrección. La fusión solo la corrige a cero cuando la velocidad GPS no supera 1 km/h y la aceleración lineal se mantiene en 0.20 m/s² o menos durante al menos 1 segundo. Una IMU aparentemente quieta no reemplaza una velocidad GPS superior a 1 km/h.

La velocidad corregida se usa para la telemetría/riesgo; la validez del fix, la posición, la hora y la muestra GPS que leen otros módulos siguen proviniendo del snapshot original. La impresión completa opcional del Master incluye la velocidad usada, la muestra GPS cruda y sus banderas de validez. Este criterio es experimental: no integra aceleración para estimar velocidad durante la marcha ni sustituye una validación con referencia externa.

## API documentada

| Función | Parámetros y retorno | Uso |
|---|---|---|
| `gps_module_start()` | Sin parámetros; `void`. | Configura la UART del GPS y crea la tarea lectora; se llama durante el arranque del Master. |
| `gps_module_get_snapshot(snapshot)` | Destino `gps_module_snapshot_t`; devuelve `bool`. | Copia muestra, resultado de validación y velocidad mostrada; devuelve `false` antes de recibir datos. |
| `gps_device_init()` | Sin parámetros; `void`. | Instala UART/event queue usando el puerto, RX/TX, baudios y tamaños configurados. |
| `gps_device_read_line(line, line_size, timeout)` | Buffer, capacidad y timeout FreeRTOS; devuelve `bool`. | Extrae una sentencia NMEA completa. `false` indica timeout/falta de línea, no sentencia corrupta. |
| `gps_device_get_stats(stats)` | Destino de contadores UART; `void`. | Copia overflow, buffer lleno, errores de trama/paridad y líneas excesivas. |
| `gps_sample_init(sample)` | Muestra GPS a inicializar; `void`. | Limpia el acumulador antes de procesar sentencias. |
| `gps_nmea_process_line(sample, line, received_us, result)` | Muestra mutable, línea NMEA, tiempo monotónico µs y resultado; devuelve `bool`. | Verifica checksum y actualiza datos RMC/GGA reconocidos; no usar una sentencia sin checksum/parse válido. |
| `gps_validation_evaluate(sample, config, now_us)` | Muestra, criterios de validación y tiempo monotónico; devuelve `gps_validation_result_t`. | Clasifica presencia, fix, antigüedad, desfase de época, satélites y HDOP. `usable_for_speed` es calidad de entrada, no una garantía de seguridad. |
| `gps_validation_state_name(state)` | Estado GPS; devuelve cadena constante. | Convierte el enum a etiqueta de diagnóstico. |
| `gps_speed_check(previous, current, elapsed_ms, config)` | Dos muestras, intervalo y límites; devuelve `gps_speed_check_t`. | Comprueba rango y cambio/aceleración de velocidad; es una validación secundaria, no un umbral de riesgo LTR. |
| `gps_speed_from_coordinates(previous, current, elapsed_ms)` | Dos posiciones y tiempo transcurrido; devuelve velocidad/validez. | Calcula velocidad geográfica media, usada solo como comprobación secundaria. |
| `gps_imu_fusion_reset()` | Sin parámetros; `void`. | Reinicia las muestras, temporizadores y estado de reposo; se llama al inicio. |
| `gps_imu_fusion_update_acceleration(ax, ay, az, sample_time_us)` | Aceleraciones lineales m/s² y marca monotónica µs; `void`. | Actualiza magnitud y candidato a reposo. No contar dos veces la misma marca temporal. |
| `gps_imu_fusion_evaluate(gps_speed_kmh, gps_measurement_valid, gps_sample_time_us, now_us)` | Velocidad GPS, validez, marca de muestra y tiempo actual; devuelve `gps_imu_fusion_result_t`. | Corrige a cero solo con aceleración ≤0,20 m/s² continua 1 s e indicación GPS ≤1 km/h; de otro modo conserva GPS válido. |

### Constantes de aceptación y fusión

Los valores editables del GPS están en `Cisterna LTR → Ajustes avanzados →
GPS y vigencia de lecturas`: UART2/9600 baudios, periodo esperado 1000 ms,
edad máxima 1800 ms, desfase RMC/GGA ≤200 ms, mínimo 4 satélites, HDOP ≤4,0,
velocidad máxima 180 km/h, aceleración máxima 25 km/h/s y tolerancia de
confirmación 10 km/h. Los umbrales de fusión declarados en
`gps_imu_fusion.c` son 0,20 m/s² para reposo, 0,35 m/s² para movimiento,
2,00 m/s² para impacto, 1,00 km/h para reposo GPS y 1 s para confirmarlo.
Los datos IMU deben tener ≤1 s; el GPS anterior para comparar, ≤2,5 s.

Los campos de configuración GPS no son filtros físicos de seguridad. Si se
cambian, revisar las razones de validación y la salida con referencia GPS
externa. Véanse [`driver/gps_config.h`](driver/gps_config.h) y
[`gps_imu_fusion.c`](gps_imu_fusion.c).
