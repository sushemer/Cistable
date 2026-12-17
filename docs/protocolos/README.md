# Protocolos de comunicación

Los protocolos de la versión activa se implementan en
[`firmware/`](../../firmware/). ESP-NOW es el enlace principal entre los dos
nodos; el modo opcional RS-485/Modbus RTU conecta el Slave con el sensor de nivel.
Por defecto se utiliza agua fija al 100%, sin activar ese sensor. El código
también conserva una ruta auxiliar Wi-Fi/UDP hacia un servicio local externo,
cuyo receptor no está incluido en el repositorio.

## ESP-NOW: MasterEsp ↔ SlaveEsp

El formato activo está declarado en
[`rear_sensor_payload.h`](../../firmware/shared/rear_sensor_payload.h):
`RearSensorPayload` v1 de **65 bytes** contiene cabecera, boot, secuencia,
relojes de envío/orientación/aceleración y aceleración X/Z. Su cuerpo
`TankPayload`, descrito a continuación, conserva **17 bytes**:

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
| `0x02` | 1 | `STATUS_RS485_OK` | Nivel de agua válido; también se activa en los modos fijos. No prueba por sí solo una lectura física RS-485. |
| `0x04` | 2 | `STATUS_WATER_SIMULATED` | Nivel de banco o lleno supuesto, modos 1 y 3; no corresponde a una medición física. |
| `0x08` | 3 | `STATUS_WATER_FIXED_FULL` | Tanque lleno supuesto, independiente de la escala del otro nodo. |

Master devuelve diagnóstico de 250 bytes y, además, estado de calibración de
76 bytes (`calibration_payload.h`) aproximadamente a 1 Hz. La muestra antigua
de 17 bytes no completa la nueva referencia trasera por carecer de relojes de
lectura. Se admite el retorno histórico de 46 bytes para registro limitado.

Por defecto el canal es 1 y el Slave transmite cada 20 ms; ambos ajustes
están en menuconfig. Los dos
firmwares deben conservar el mismo orden, tipos, unidades y empaquetado.
MasterEsp y SlaveEsp tienen objetivo ESP32-S3 (`esp32s3`). Los GPIO de ambos
nodos son configurables en menuconfig; el mapa de SlaveEsp está descrito en
[`firmware/SlaveEsp/`](../../firmware/SlaveEsp/).

## Telemetría de respuesta: MasterEsp → SlaveEsp

El retorno usa [`DiagnosticPayload`](../../firmware/shared/diagnostic_payload.h)
v1, **250 bytes** cada 100 ms por defecto tras aprender el peer del Slave. Incluye cabecera
magic/versión/tamaño, arranque/secuencia/tiempo relativo del Master, el resumen
LTR de 46 bytes, IMU frontal, GPS, resultados por componente y estados de tare.
Los `static_assert` C/C++ comprueban el límite de ESP-NOW v1.

El Slave valida MAC, longitud, magic, versión, tamaño y estados antes de
encolar. Acepta 46 bytes antiguos como `legacy=1`, sin detalle individual de
GPS/IMU frontal. El Slave antiguo no acepta los 250 bytes: actualizar ambos.
El riesgo añade `3=desconocido` a verde/precaución/peligro. La falta de fecha
GPS deja sus columnas vacías y no elimina las filas. Esquema de archivos,
calidad, tiempos y banderas en el [registrador](../../firmware/SlaveEsp/)
y el [conversor](../../tools/analisis_microsd/).

## RS-485 / Modbus RTU: SlaveEsp ↔ sensor de nivel

El modo real del Slave usa por defecto UART2 a **9600 baudios, 8N1**, dirección Modbus **1**, función
`0x03` (lectura de registros de retención) y registro `0x0004`, leyendo un
registro de 16 bits. El CRC es CRC-16/Modbus y se transmite primero el byte
bajo. GPIO, UART, baudios, paridad, parada, dirección, función, registro y timeout
se configuran en menuconfig del [Slave](../../firmware/SlaveEsp/).

La lectura solo se considera válida si la respuesta coincide en longitud,
dirección, función, cantidad de bytes y CRC. En modo real, el relé es opcional:
se puede alimentar el sensor externamente o configurar su polaridad y ciclo.
El predeterminado
actual `NODE_WATER_MODE=3` utiliza 100% fijo supuesto sin activar sensor ni relé,
marcado simulado. `0` deshabilita agua; `1` simula un nivel y `2` habilita
Modbus/relé reales. En el payload, el bit 0 (`0x01`) indica IMU válida, el bit 1 (`0x02`) nivel
válido, el bit 2 (`0x04`) nivel simulado y el bit 3 (`0x08`) tanque lleno
supuesto. El modo 3 activa los bits 1, 2 y 3; conserva sus 17 bytes. Consulta
[`SlaveEsp/`](../../firmware/SlaveEsp/) para los tiempos y el resto del mapa
de pines.

## Servicio auxiliar Wi-Fi / UDP

Este enlace es independiente del intercambio ESP-NOW. Ambos nodos se
inician en modo estación. Si el cliente auxiliar está habilitado, buscan el
SSID configurado, `Cisterna_LTR_AP` por defecto, durante hasta
10 segundos en la búsqueda inicial. Los reportes requieren asociación e IP y se envían al destino
`192.168.4.1:5000` (intervalo inicial de 2 segundos). También escuchan
comandos de configuración. Canal, SSID, contraseña, puerto e intervalo inicial
se ajustan en menuconfig; la IP de destino permanece fija en `192.168.4.1`.
La ausencia del servicio local se registra como timeout y no detiene ESP-NOW. No hay un
receptor UDP implementado en este repositorio.

El formato, los encabezados, los comandos y el CRC-8 XOR están definidos en
[`network_protocol.h`](../../firmware/shared/network_protocol.h). Cualquier
cambio debe mantenerse compatible con los dos clientes y con el servicio
receptor que se despliegue por separado.

El estado UDP añade `NETWORK_RISK_UNKNOWN=3` sin cambiar el tamaño del paquete.
El Master informa el mismo riesgo de pantalla/SD; el Slave no clasifica LTR y
mantiene desconocido. Pérdida/cambio de IP invalida los sockets y estos se
recrean; la falta del servicio auxiliar no impide calibración, sensores o SD.
La secuencia de eventos y los requisitos de sockets se contrastaron con la
[guía de Wi-Fi de ESP-IDF 5.5.2](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32s3/api-guides/wifi.html#ip-event-sta-got-ip).
