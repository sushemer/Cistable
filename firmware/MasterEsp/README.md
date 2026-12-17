# MasterEsp

Firmware del nodo **master** de un sistema de monitorización de estabilidad para un vehículo cisterna. Está desarrollado con **ESP-IDF 5.5.2** para un **ESP32-S3**.

El master:

- Lee la IMU BNO085 frontal por SPI.
- Recibe del nodo trasero, mediante ESP-NOW, la IMU trasera y el nivel de agua.
- Devuelve al nodo trasero la telemetría LTR calculada cada 100 ms.
- Lee y valida la velocidad/posición de un GPS6MV2 por UART.
- Calcula el `Load Transfer Ratio` (LTR), riesgos estáticos y dinámicos, velocidad segura y efecto del movimiento del agua.
- Muestra el estado en una pantalla ST7796S usando LVGL.
- Inicia, además, un cliente Wi-Fi/UDP auxiliar para reportes y comandos de un
  servicio local externo. Esta ruta no es el enlace entre los nodos y su
  receptor no está incluido en el repositorio.

> Este documento describe el estado actual del código. Antes de cambiar el cableado o el protocolo inalámbrico, hay que actualizar tanto este proyecto como el firmware del nodo trasero.

## 1. Arquitectura general

```text
                         ┌────────────────────────┐
 BNO085 frontal ────────►│                        │
 GPS6MV2 ───────────────►│       Master ESP32-S3  │────► LCD ST7796S
 Nodo trasero ─ ESP-NOW ►│                        │
                         └────────────────────────┘
```

El punto de entrada está en [`main/main.c`](main/main.c). `app_main()` crea los servicios y tareas, mientras que `sensor_task()` reúne las muestras y calcula la telemetría.

El perfil LTR se edita con `idf.py menuconfig` → **Cisterna LTR**: datos del vehículo,
sensibilidad en porcentaje, calibración y ajustes avanzados. Se conservan los valores
anteriores como predeterminados y los perfiles finos guardados. El perfil local se valida y aplica
al encender; no espera una configuración por red. Cada ajuste incluye ayuda en menuconfig.

### Flujo de arranque

1. Imprime la MAC, valida/aplica el perfil local y valida el pinout; si este falta, no activa periféricos.
2. Crea el mutex de telemetría e inicializa SPI de pantalla y GPS.
3. Crea las tareas de IMU frontal, pantalla, ESP-NOW, sensores y GUI.
4. IMU/ESP-NOW reintentan su inicialización cada cinco segundos si faltan.
5. La pantalla espera dos segundos antes de inicializar LVGL.
6. Cada IMU completa la ventana de tare; el GPS puede llegar después.

## 2. Organización del proyecto

| Ruta | Responsabilidad |
|---|---|
| [`main/main.c`](main/main.c) | Orquestación, calibración, cálculo de telemetría, tareas y logs. |
| [`main/tank_payload.h`](main/tank_payload.h) | Formato binario del paquete recibido del nodo trasero. |
| [`../shared/master_telemetry_payload.h`](../shared/master_telemetry_payload.h) | Formato binario de telemetría LTR compartido entre Master y Slave. |
| [`main/board_spi_pins.h`](main/board_spi_pins.h) | Bus SPI compartido y chip-select del LCD. |
| [`main/board_spi_pins.c`](main/board_spi_pins.c) | Inicialización del bus SPI común. |
| [`main/modules/imu/`](main/modules/imu/) | Configuración de la BNO085 frontal y acceso a su última muestra. |
| [`main/modules/gps/`](main/modules/gps/) | UART, parser NMEA, validación y cálculo de velocidad del GPS. |
| [`main/modules/ltr/`](main/modules/ltr/) | Cálculo del LTR y de la aceleración lateral segura. |
| [`main/modules/pendulum/`](main/modules/pendulum/) | Modelo de péndulo para simular el movimiento del agua. |
| [`main/modules/display/`](main/modules/display/) | Driver ST7796S, LVGL, interfaz de riesgo e imágenes de vehículos. |
| [`Apoyo/field_espnow/`](Apoyo/field_espnow/) | Inicialización de Wi-Fi/ESP-NOW y cola de recepción. |
| [`Apoyo/imu_bno085/`](Apoyo/imu_bno085/) | Adaptador C++ del driver externo de la BNO085. |
| [`main/network_client.c`](main/network_client.c) | Cliente auxiliar Wi-Fi/UDP y recepción de comandos locales. |
| [`CMakeLists.txt`](CMakeLists.txt) | Componentes externos y configuración del proyecto ESP-IDF. |
| [`main/CMakeLists.txt`](main/CMakeLists.txt) | Fuentes, includes y dependencias del componente principal. |

## 3. Hardware y pines

El menú **Cistable: hardware y comunicación → 1. Pines y cableado** trae el
cableado activo publicado del Master. Se puede editar cada GPIO antes de
confirmar el cableado del módulo. Los antiguos `master_pins.h` no se incluyen.

| Señal | GPIO predeterminados del Master |
|---|---|
| LCD SPI2 | MOSI 11, MISO 13, SCLK 12, CS 10, DC 9, RESET 8 |
| IMU frontal SPI3 | MOSI 6, MISO 7, SCLK 5, CS 4, HINT 15, RESET 16 |
| GPS UART2 | RX 18; TX sin conexión (`UART_PIN_NO_CHANGE`) |
| BOOT del S3 | GPIO 0; habilitado por defecto, configurable desde «Usar BOOT para seleccionar el vehículo» |

La confirmación del cableado y las comprobaciones de GPIO se mantienen antes
de iniciar periféricos. La MAC propia se imprime antes de esa comprobación.

| Componente | Opciones de pines del menú | Bus |
|---|---|---|
| LCD ST7796S | LCD SCLK/MOSI/MISO/CS/DC/RST | SPI2 |
| BNO085 frontal | IMU MOSI/MISO/SCLK/CS/HINT/RST | SPI3, 3 MHz por defecto |
| GPS6MV2 | GPS RX y TX opcional | UART2, 9600 8N1 por defecto |
| Botón de selección | Botón físico opcional | Pull-up y activo bajo |

LCD MISO y LCD RESET admiten `-1` si no se usan. El botón se habilita o
deshabilita con su opción del menú, conservando GPIO 0 como referencia. PS0/PS1 del BNO085
deben seleccionar SPI. La IMU genera reportes cada 20 ms y su servicio se
consulta cada 2 ms. El perfil de memoria es S3 N16R8 (16 MB flash, 8 MB PSRAM
octal); confirmar el módulo antes de cargar. SPI, reportes y pausas se ajustan
en **2. IMU, periodos y pantalla**; MAC/canal en **3. Radio y red auxiliar**.
Los campos del menú indican unidades y límites de cada parámetro.

### GPS6MV2

Los criterios de calidad siguen en
[`gps_config.h`](main/modules/gps/driver/gps_config.h): al menos cuatro
satélites, HDOP ≤ 4,0, edad ≤ 1800 ms y diferencia de época RMC/GGA ≤ 200 ms.

La velocidad no debe tratarse como válida hasta que `gps.validation.usable_for_speed` sea verdadero.

Para la telemetría, `main.c` compara esa velocidad validada con las muestras nuevas y recientes de aceleración lineal de la IMU frontal. Si la IMU falta o está obsoleta, se usa la velocidad GPS sin corregir. Solo se corrige a cero una velocidad GPS de hasta 1 km/h tras confirmar aceleración de 0.20 m/s² o menos durante 1 segundo; fuera de ese caso se conserva la lectura GPS. La posición, hora, calidad del fix y snapshot crudo del GPS no se alteran, y la fusión no afecta a las funciones de lectura de GPS o IMU.

La fusión es una corrección experimental de baja velocidad/parado, no una integración inercial de aceleración para estimar velocidad durante la marcha. Validar sus umbrales con datos de referencia antes de usarla para decisiones de seguridad.

## 4. Protocolo del nodo trasero

La trama trasera activa es `RearSensorPayload` v1 de **65 bytes**, con
marcas de lectura/envío, boot, secuencia y aceleración XYZ. El cuerpo
`TankPayload` de 17 bytes permanece embebido. La trama antigua de 17 bytes
se reconoce para observación, pero no completa el nuevo tare trasero.

| Bytes | Campo | Unidad |
|---:|---|---|
| 0-3 | `roll_1` | grados |
| 4-7 | `pitch_1` | grados |
| 8-11 | `ay_1` | m/s² |
| 12-15 | `water_level` | escala del sensor, 0-120 |
| 16 | `sensor_status_flags` | bits de estado |

Flags definidos en [`main/tank_payload.h`](main/tank_payload.h):

- `STATUS_IMU2_OK` (`0x01`, bit 0): la IMU del Slave está válida.
- `STATUS_RS485_OK` (`0x02`, bit 1): hay un nivel utilizable. En modos de
  agua fija también se activa; no demuestra una lectura física RS-485.
- `STATUS_WATER_SIMULATED` (`0x04`, bit 2): el nivel es simulado, por lectura
  fija de banco o lleno supuesto.
- `STATUS_WATER_FIXED_FULL` (`0x08`, bit 3): el Slave supone el tanque lleno;
  el Master utiliza su propia escala completa.

El canal ESP-NOW está fijado a `1` en `main.c` (`ESPNOW_CHANNEL`). El master registra su MAC al arrancar. El tiempo máximo aceptado sin recibir datos del esclavo es de tres segundos (`SENSOR_TIMEOUT_US`).

Al recibir una trama del Slave, el Master aprende la MAC STA de origen y
envía `DiagnosticPayload` v1 de **250 bytes** cada 100 ms. Incluye el resumen
`MasterTelemetryPayload` de 46 bytes, además de IMU frontal, calidad/edad de
GPS, resultados individuales, estados de tare, arranque y secuencia. La fecha
UTC procede del RMC y solo se marca válida con fecha/fix utilizables.

El Slave guarda archivos separados por componente desde el inicio de la sesión,
aunque no haya hora GPS. Conserva tiempos relativos y UTC/Tijuana del RMC cuando
existe. Cada nodo limita el radio a un envío pendiente. Actualizar ambos
firmwares: el Slave antiguo no acepta el retorno de 250 bytes. Véase la
[README del Slave](../SlaveEsp/) y
[`diagnostic_payload.h`](../shared/diagnostic_payload.h).

**Regla importante:** si se modifica `TankPayload`, modificar también el emisor y mantener idénticos el orden, tipos, unidades y tamaño de la estructura.

### Cliente Wi-Fi/UDP auxiliar

`network_init_task` espera a que ESP-NOW esté inicializado y luego inicia el
cliente declarado en `main/network_client.c`. Las opciones de red se ajustan
desde menuconfig.
Busca el AP en canal 1 durante hasta 10 s
el SSID `Cisterna_LTR_AP` (configurado en
[`../shared/network_protocol.h`](../shared/network_protocol.h)); al conectarse,
envía reportes UDP a `192.168.4.1:5000`, con intervalo inicial de 2 s, y
escucha comandos locales, incluida la configuración del tanque `0x2D`.
Si el servicio no está disponible, se registra el timeout; el cálculo y el
intercambio ESP-NOW continúan. El receptor de estos datagramas no forma parte
del repositorio y no se requiere conexión celular ni a la nube.

## 5. Cálculo de telemetría y riesgos

Los parámetros físicos se ajustan en **menuconfig → Cisterna LTR →
1. Datos del vehículo y tanque**:

- **Modelo inicial si no hay selección guardada** define el pequeño o el grande
  que se usa cuando NVS no contiene una selección válida y utilizable.
- **Modelo A: pequeño** conserva los valores que se estaban usando y permite
  ajustar sus ocho medidas, sin perder las opciones guardadas anteriormente.
- **Modelo B: grande** tiene campos independientes con supuestos para pruebas:
  vía 2000 mm, entre ejes 4200 mm, masa 8000 kg, CG vacío/lleno 1400/1800 mm y
  tanque de 2300 × 1500 × 4000 mm (ancho × alto × largo). No corresponden a un
  modelo identificado ni a medidas verificadas del grande. Reemplazarlos por
  sus datos reales; `0` permite marcar una medida pendiente y bloquea su selección.
- La densidad del líquido y la sensibilidad de las alertas siguen siendo comunes.

Ambos menús de medidas permanecen accesibles al cambiar de modelo para conservar
los ajustes de cada uno. La pantalla arranca resaltando la silueta restaurada
desde NVS o la predeterminada de menuconfig. Una pulsación sostenida de
**BOOT (GPIO 0) durante 1,2 s** alterna
los perfiles completos, incluida masa y distancia entre ejes; la próxima
actualización muestra la silueta y el riesgo del mismo perfil. Cada pulsación
actúa una vez: soltar antes de repetir. El GPIO, habilitación y duración se
ajustan en **Cistable: hardware y comunicación → 1. Pines y cableado**.
El cambio se rechaza si una velocidad GPS válida indica movimiento. Sin GPS
el operador debe comprobar que está detenido. No se repite la calibración IMU.
El modelo seleccionado se guarda en la flash interna mediante NVS y se recupera
al reiniciar o apagar/encender. Solo se guarda el identificador del modelo;
sus medidas siguen viniendo de menuconfig y las IMU se calibran al encender.
La escritura ocurre al cambiar de selección, fuera del mutex de sensores;
restaurar o seleccionar de nuevo el modelo ya guardado no vuelve a escribir.
Si falla la escritura, el modelo aplicado sigue funcionando en RAM y se avisa
por consola que no quedó guardado. Borrar la flash/NVS elimina la selección.
Mantener BOOT durante un reinicio activa el modo de descarga habitual del S3.
Estos valores son parámetros del código, no medidas físicas nuevas confirmadas.

Los predeterminados conservados para el pequeño son:

| Constante | Valor actual | Uso |
|---|---:|---|
| `VEHICLE_TRACK_M` | 1.60 m | Ancho de vía. |
| `VEHICLE_WHEELBASE_M` | 3.80 m | Distancia entre ejes. |
| `VEHICLE_GROSS_MASS_KG` | 5443 kg | Masa usada en el modelo del vehículo. |
| `CG_HEIGHT_EMPTY_M` / `CG_HEIGHT_FULL_M` | 1.20 / 1.50 m | Altura del centro de gravedad según llenado. |
| `WATER_TANK_SEMI_AXIS_A_M` / `WATER_TANK_SEMI_AXIS_B_M` | 1.10 / 0.62 m | Semiejes de la sección elíptica del tanque. |
| `WATER_TANK_LENGTH_M` | 3.04 m | Longitud del tanque usada por el modelo de volumen. |
| `WATER_SENSOR_FULL_SCALE` | 120 | Escala máxima de la lectura de nivel. |
| `STATIC_RISK_LTR_THRESHOLD` | 0.35 | Umbral de advertencia estática. |
| `PITCH_LTR_WARNING_THRESHOLD` | 0.45 | Umbral de advertencia longitudinal. |
| `CRITICAL_LTR_THRESHOLD` | 0.80 | Umbral crítico. |
| `STATIC_RISK_ROLL_THRESHOLD_DEG` | 8° | Umbral de inclinación lateral. |
| `PITCH_DEADBAND_DEG` / `STATIC_PITCH_RISK_THRESHOLD_DEG` | 10° / 15° | Se resta la zona muerta antes del umbral: aviso angular desde 25° medidos respecto al cero. |
| `REFERENCE_TURN_RADIUS_M` | 45 m | Radio usado para la predicción de giro. |

El módulo [`main/modules/ltr/ltr_module.h`](main/modules/ltr/ltr_module.h) usa:

```text
ay_efectiva = ay * cos(roll) + g * sin(roll)
LTR = 2 * h * ay_efectiva / (ancho_de_via * g)
```

La aceleración lineal de la IMU ya excluye la gravedad; no se debe restar `g` otra vez antes de llamar a `ltr_calculate()`.

### Nivel de agua y modelo de péndulo

`WATER_LEVEL_OVERRIDE` controla el origen del nivel:

- `-1`: usar la lectura recibida del nodo trasero.
- `0` a `120`: usar un valor fijo para pruebas.

El valor actual en [`main/main.c`](main/main.c) es `-1`, por lo que se usa la lectura del nodo trasero. Para probar con un nivel fijo, cambiarlo a un valor entre `0` y `120` y recompilar.

El modo de péndulo entra a 10% de volumen y permanece hasta bajar a 5% o subir
a 75%. Se utiliza una aproximación lateral dependiente del llenado con d=bp e
I=mp*ap²; su frecuencia coincide con la calculada. Las longitudes fijas son
respaldos, no el modelo completo de Trammel. El peralte usa aceleración frontal
medida y un reloj independiente. Véase la
[auditoría matemática](FUNDAMENTACION_MATEMATICA_Y_PENDIENTES.md) para fórmulas,
pruebas y parámetros físicos todavía por confirmar.

### Tare automático

Al arrancar se exige, por defecto, una ventana continua de tres segundos estables para
cada IMU, con al menos 30 muestras frontales y 15 traseras. Se verifica rango
roll/pitch ≤ 0,5°, aceleración ≤ 0,20 m/s² y, en el frontal, giro ≤ 0,05 rad/s.
Una separación > 500 ms, movimiento o muestra inválida reinicia la ventana.
Duración, muestras mínimas y criterios se ajustan en **Cisterna LTR →
3. Calibración al encender** y **4. Ajustes avanzados**; las cifras anteriores
corresponden al perfil predeterminado.
Solo se aplican offsets cuando termina cada ventana.

Debe mantenerse el vehículo detenido en la referencia nivelada prevista: una
IMU estable no demuestra reposo. No necesita GPS para terminar el tare; si ya
hay velocidad GPS válida > 1 km/h, no acepta la ventana. Puede completar el
tare bajo techo y salir sin reiniciar; un fix posterior se incorpora sin
recalibrar. `telemetry_tare_sensors()` reinicia ventanas y estimador de peralte.
Sin GPS la velocidad permanece desconocida; un fix posterior se incorpora
sin cambiar los ceros de las IMU. Si solo reinicia el Slave, el Master conserva
la referencia trasera ya completada y vuelve a usar sus lecturas cuando son
válidas y vigentes. Si la referencia aún estaba incompleta, reinicia esa ventana.

La opción **3. Calibración al encender → Habilitar recalibración por consola
(t + Enter)** está deshabilitada por defecto. Si se activa y se recompila el
Master, permite repetir la referencia desde un terminal serial. Debe hacerse
detenido y nivelado; no depende de activar la impresión completa del monitor.

## 6. Tareas y concurrencia

| Tarea | Prioridad | Pila | Función |
|---|---:|---:|---|
| `imu_init` | 3 | 4096 | Inicializa/reintenta la BNO085. |
| `display_init` | 2 | 8192 | Espera el arranque de la pantalla e inicia LCD/LVGL. |
| `espnow_init` | 3 | 4096 | Inicializa/reintenta ESP-NOW. |
| `rollover_sensor` | 5 | 8192 | Recibe sensores, calcula telemetría y registra datos. |
| `rollover_gui` | 2 | 4096 | Obtiene GPS y actualiza la pantalla. |
| `network_init` | 2 | 4096 | Inicia el cliente auxiliar después de ESP-NOW. |
| `master_serial` | 1 | 8192 | Solo con impresión completa habilitada: escribe las copias encoladas de los datos. |

La telemetría compartida (`s_telemetry`, IMU frontal y datos traseros) se protege con `s_data_mutex`. Si se añade una lectura o escritura a esas variables desde otra tarea, usar el mismo mutex. LVGL tiene además su propio bloqueo interno en el módulo de pantalla.

Además, `gps_module_start()` crea `gps_reader` (prioridad 5, pila 6144), el
driver BNO085 crea su tarea de servicio, y el puerto de pantalla crea `LVGL`
(prioridad 2, pila 8192). Esas tareas pertenecen a sus módulos y no se crean
directamente en `app_main()`.

## 7. Compilar, grabar y monitorizar

Abrir una terminal con el entorno de ESP-IDF activo y ejecutar desde la raíz:

```powershell
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash
idf.py -p COMx monitor
```

Sustituir `COMx` por el puerto real. Para recompilar después de cambiar `CMakeLists.txt`, dependencias o configuración de componentes:

```powershell
idf.py fullclean
idf.py build
```

Para cambiar opciones de ESP-IDF:

```powershell
idf.py menuconfig
```

ESP-IDF genera `sdkconfig` a partir de [`sdkconfig.defaults`](sdkconfig.defaults)
y del perfil S3. Usar `menuconfig` para los ajustes; revisar valores antiguos
si ya existía un `sdkconfig` de otra placa.

## 8. Cómo modificar el sistema

La impresión se activa/desactiva en **Cistable: hardware y comunicación →
6. Monitor serial del Master → Imprimir datos completos del Master**. Está
activada por defecto y tiene su propio periodo de diagnóstico/LTR. En el mismo
menú se elige qué líneas imprimir: diagnóstico, cada paquete de la IMU trasera
y calibración. Los datos se copian a una cola limitada sin esperar escrituras
desde la tarea de sensores. Los mensajes de servicio/error permanecen
disponibles al desactivarla. El [script de captura](../../tools/capturar_monitor_serial.py)
guarda el monitor en `.log` y CSV, y las [instrucciones](../../tools/analisis_serial/)
explican la captura y la conversión a Excel.

### Cambiar un pin

Editar **menuconfig → Cistable: hardware y comunicación → 1. Pines y cableado**,
comprobar el cableado y recompilar. Las macros internas `NODE_*` toman esos
valores; no editar los drivers. No asignar pines de memoria interna o de la consola.

### Cambiar un umbral o constante física

Usar **menuconfig → Cisterna LTR** para vehículo, tanque, sensibilidad y filtros.
Confirmar el efecto en los logs `[DATA] IMU_A`. No cambiar un umbral de seguridad basándose solo en la pantalla: validar también el LTR firmado, el LTR predicho y la calidad de los sensores.

### Cambiar la interfaz

- Layout, colores y textos: [`main/modules/display/interface.c`](main/modules/display/interface.c).
- Puente de telemetría a la pantalla: [`main/modules/display/display_module.c`](main/modules/display/display_module.c).
- Driver, resolución y pines LCD: [`main/modules/display/display_port.c`](main/modules/display/display_port.c).
- Imágenes de vehículos: [`main/modules/display/recursos/`](main/modules/display/recursos/).

### Añadir un sensor o módulo

1. Crear una interfaz `.h` pequeña con funciones de `start` y `get/snapshot`.
2. Ejecutar su tarea propia si la lectura es bloqueante.
3. Copiar la muestra bajo `s_data_mutex` si la consume `sensor_task()` o `gui_task()`.
4. Añadir el archivo fuente y las dependencias en [`main/CMakeLists.txt`](main/CMakeLists.txt).
5. Añadir una línea de log y, si corresponde, un campo en `display_telemetry_t`.

## 9. Diagnóstico rápido

| Síntoma | Revisar |
|---|---|
| `IMU no disponible` | GPIO de IMU en menuconfig, PS0/PS1, alimentación y conflicto de SPI3. |
| `ESP-NOW no disponible` o `SIN_RX` | Canal 1, alimentación del esclavo, tamaño de `TankPayload` y MAC/paquetes recibidos. |
| `GPS SIN_FIX_UTIL` | `NODE_GPS_RX`, 9600 baudios, antena, satélites, HDOP y antigüedad de la muestra. |
| Pantalla apagada | SPI2, CS/DC/RST, alimentación y dependencia ST7796S. |
| El nivel no cambia | El perfil actual supone 100%; para medir cambiar el modo de agua en ambos nodos. |
| Tare incorrecto | Mantener el vehículo quieto durante el arranque y comprobar los mensajes de finalización. |

## 10. Dependencias y notas de mantenimiento

Las dependencias declaradas directamente están en [`main/idf_component.yml`](main/idf_component.yml): LVGL 9.3.0 y el driver ST7796. Los componentes propios adicionales se conectan desde [`CMakeLists.txt`](CMakeLists.txt).

El driver externo de BNO08x se documenta en [`Apoyo/README.md`](Apoyo/). Si falta `Apoyo/components/esp32_BNO08x`, instalarlo según esas instrucciones antes de compilar.

No editar el contenido de `build/` ni de `managed_components/` para corregir el firmware. Son artefactos generados o dependencias administradas; los cambios permanentes deben hacerse en `main/`, `Apoyo/`, `CMakeLists.txt`, `main/CMakeLists.txt`, `main/idf_component.yml` o mediante `menuconfig`.
