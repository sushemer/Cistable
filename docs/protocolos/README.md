# Protocolos de comunicación

Los protocolos de la versión activa se implementan en
[`firmware/`](../../firmware/). ESP-NOW es el enlace principal entre los dos
nodos; RS-485/Modbus RTU conecta el Slave con el sensor de nivel. El código
también conserva una ruta auxiliar Wi-Fi/UDP hacia un servicio local externo,
cuyo receptor no está incluido en el repositorio.

## ESP-NOW: MasterEsp ↔ SlaveEsp

El formato común está declarado en
[`TankPayload`](../../firmware/MasterEsp/main/tank_payload.h) y duplicado
compatiblemente en `firmware/SlaveEsp/main/main.cpp`. La estructura está
empaquetada y debe medir exactamente **17 bytes**:

| Desplazamiento | Tamaño | Campo | Interpretación |
|---:|---:|---|---|
| 0 | 4 bytes | `roll_1` | Roll en grados. |
| 4 | 4 bytes | `pitch_1` | Pitch en grados. |
| 8 | 4 bytes | `ay_1` | Aceleración lineal Y en m/s². |
| 12 | 4 bytes | `water_level` | Lectura del registro de nivel o valor de prueba. |
| 16 | 1 byte | `sensor_status_flags` | Estado de IMU, RS-485 y simulación. |

Los cuatro primeros campos son `float` de 32 bits. Las banderas actuales son:

| Máscara | Bit | Símbolo | Significado |
|---:|---:|---|---|
| `0x01` | 0 | `STATUS_IMU2_OK` en Master (`STATUS_IMU1_OK` en Slave) | IMU del Slave válida y actualizada. |
| `0x02` | 1 | `STATUS_RS485_OK` | Última lectura del sensor de nivel por RS-485 válida. |
| `0x04` | 2 | `STATUS_WATER_SIMULATED` | Nivel generado por `WATER_SENSOR_TEST_MODE`, no por una lectura física. |

El canal configurado es 1 y el Slave transmite cada 20 ms. Los dos
firmwares deben conservar el mismo orden, tipos, unidades y empaquetado. El
`sdkconfig` vigente del Slave selecciona ESP32 clásico; su mapa de pines está
en [`SlaveEsp/`](../../firmware/SlaveEsp/).

## Telemetría de respuesta: MasterEsp → SlaveEsp

`MasterTelemetryPayload` se define en
[`master_telemetry_payload.h`](../../firmware/shared/master_telemetry_payload.h)
y tiene un tamaño empaquetado de **46 bytes**. Se envía cada 100 ms después de
que el Master aprende la MAC del Slave desde una trama válida.

| Desplazamiento | Tamaño | Campo |
|---:|---:|---|
| 0 | 4 bytes | `magic` (`0x4D544C52`). |
| 4 | 1 byte | `gps_time_valid`. |
| 5 | 2 bytes | `utc_year`. |
| 7–11 | 5 bytes | `utc_month`, `utc_day`, `utc_hour`, `utc_min`, `utc_sec`. |
| 12–43 | 32 bytes | Ocho `float`: velocidad, LTR firmado/absoluto/predicho, aceleración lateral efectiva, roll, pitch y nivel porcentual. |
| 44 | 1 byte | `current_risk_state`: 0 seguro, 1 precaución, 2 crítico. |
| 45 | 1 byte | `sensor_quality`: bits 0–3 indican IMU local, IMU remota, GPS y nivel de agua válidos. |

El Slave valida el tamaño y `magic` antes de encolar la muestra para el
registrador microSD. Los campos UTC se consideran utilizables solo cuando el
Master dispone de fecha/hora RMC válida.

## RS-485 / Modbus RTU: SlaveEsp ↔ sensor de nivel

El Slave usa UART2 a **9600 baudios, 8N1**, dirección Modbus **1**, función
`0x03` (lectura de registros de retención) y registro `0x0004`, leyendo un
registro de 16 bits. El CRC es CRC-16/Modbus y se transmite primero el byte
bajo. La UART usa TX GPIO17 y RX GPIO18.

La lectura solo se considera válida si la respuesta coincide en longitud,
dirección, función, cantidad de bytes y CRC. El firmware alimenta el sensor
mediante un relé y realiza lecturas durante su ventana activa. El modo de
prueba `WATER_SENSOR_TEST_MODE` está activado en el código actual y simula
120 unidades; para validar el sensor físico debe desactivarse. Consulta
[`SlaveEsp/`](../../firmware/SlaveEsp/) para los tiempos y el resto del mapa
de pines.

## Servicio auxiliar Wi-Fi / UDP

Este enlace es independiente de los dos mensajes ESP-NOW. Ambos nodos se
inician en modo estación, buscan el SSID `Cisterna_LTR_AP` durante hasta
10 segundos y, si obtienen conexión, reportan por UDP al destino
`192.168.4.1:5000` (intervalo inicial de 2 segundos). También escuchan
comandos de configuración. El canal de radio configurado es 1. La ausencia
del servicio local se registra como timeout y no detiene ESP-NOW. No hay un
receptor UDP implementado en este repositorio.

El formato, los encabezados, los comandos y el CRC-8 XOR están definidos en
[`network_protocol.h`](../../firmware/shared/network_protocol.h). Cualquier
cambio debe mantenerse compatible con los dos clientes y con el servicio
receptor que se despliegue por separado.
