# Protocolos de comunicación

Los protocolos de la versión activa se implementan en
[`firmware/VF/`](../../firmware/VF/). ESP-NOW transporta la muestra de alta
frecuencia entre nodos; Wi-Fi/UDP lleva telemetría a ApEsp; RS-485 usa Modbus
RTU para consultar el sensor de nivel.

## ESP-NOW: MasterEsp ↔ SlaveEsp

El formato común está declarado en
[`TankPayload`](../../firmware/VF/MasterEsp/main/tank_payload.h) y duplicado
compatiblemente en `firmware/VF/SlaveEsp/main/main.cpp`. La estructura está
empaquetada y debe medir exactamente **17 bytes**:

| Desplazamiento | Tamaño | Campo | Interpretación |
|---:|---:|---|---|
| 0 | 4 bytes | `roll_1` | Roll en grados. |
| 4 | 4 bytes | `pitch_1` | Pitch en grados. |
| 8 | 4 bytes | `ay_1` | Aceleración lineal Y en m/s². |
| 12 | 4 bytes | `water_level` | Lectura del registro de nivel o valor de prueba. |
| 16 | 1 byte | `sensor_status_flags` | Estado de IMU, RS-485 y simulación. |

Los cuatro primeros campos son `float` de 32 bits. Las banderas actuales son:
bit 0, IMU trasera válida; bit 1, última lectura RS-485 válida; bit 2, nivel
simulado. El canal configurado es 1 y el Slave transmite cada 20 ms. Los dos
firmwares deben conservar el mismo orden, tipos, unidades y empaquetado.

## RS-485 / Modbus RTU: SlaveEsp ↔ sensor de nivel

El Slave usa UART2 a **9600 baudios, 8N1**, dirección Modbus **1**, función
`0x03` (lectura de registros de retención) y registro `0x0004`, leyendo un
registro de 16 bits. El CRC es CRC-16/Modbus y se transmite primero el byte
bajo. La UART usa TX GPIO17 y RX GPIO18; el GPIO18 es compartido con la
conexión de recepción del transceptor RS-485 según el cableado del proyecto.

La lectura solo se considera válida si la respuesta coincide en longitud,
dirección, función, cantidad de bytes y CRC. El firmware alimenta el sensor
mediante un relé y realiza lecturas durante su ventana activa; consulta
[`SlaveEsp/README.md`](../../firmware/VF/SlaveEsp/README.md) para los tiempos y
el resto del mapa de pines.

## Wi-Fi / UDP: nodos ↔ ApEsp

Este enlace es independiente de `TankPayload`. Los campos binarios,
encabezados, comandos y CRC XOR están definidos en
[`shared/network_protocol.h`](../../firmware/VF/shared/network_protocol.h);
la implementación del punto de acceso y los endpoints se documentan en
[`ApEsp/README.md`](../../firmware/VF/ApEsp/README.md). Cualquier cambio de
formato requiere actualizar emisor y receptor.
