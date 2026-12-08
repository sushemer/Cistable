# Interfaces y tipos compartidos

Esta carpeta contiene los formatos binarios usados por los dos proyectos de
producción y por el servicio local auxiliar. Los mensajes ESP-NOW son el
protocolo principal entre MasterEsp y SlaveEsp; el protocolo UDP es una ruta
adicional que sigue compilada y activa en ambos proyectos.

## Telemetría ESP-NOW del Master

[`master_telemetry_payload.h`](master_telemetry_payload.h) define
`MasterTelemetryPayload`, una estructura `packed` de **46 bytes**, comprobada
con `static_assert` para C y C++.

| Bytes | Campo |
|---:|---|
| 0–3 | `magic`, valor `0x4D544C52`. |
| 4 | `gps_time_valid`. |
| 5–6 | `utc_year`. |
| 7–11 | Mes, día, hora, minuto y segundo UTC. |
| 12–43 | Ocho `float`: velocidad, LTR firmado, LTR absoluto, LTR predicho, aceleración lateral efectiva, roll medio, pitch medio y nivel de agua porcentual. |
| 44 | `current_risk_state`: verde `0`, amarillo `1`, rojo `2`. |
| 45 | `sensor_quality`: bits 0–3 indican IMU del Master, IMU del Slave, GPS y nivel de agua válidos. |

El Master envía esta estructura al Slave cada 100 ms después de recibir una
muestra de sensores válida y aprender la MAC del nodo de cisterna. El Slave
comprueba el tamaño y el valor `magic`; luego registra las muestras que
incluyen una fecha y hora UTC válidas en CSV sobre microSD.

## Muestra de sensores ESP-NOW

`TankPayload` no está declarado en `shared/`: el formato se mantiene en
[`MasterEsp/main/tank_payload.h`](../MasterEsp/main/tank_payload.h) y se
replica en la implementación activa de
[`SlaveEsp/main/main.cpp`](../SlaveEsp/main/main.cpp). Tiene **17 bytes**:
cuatro `float` de 32 bits (`roll_1`, `pitch_1`, `ay_1`, `water_level`) y un
byte `sensor_status_flags`. Los dos extremos deben mantener el mismo orden,
unidades y empaquetado. Sus banderas son:

| Máscara | Símbolo | Significado |
|---:|---|---|
| `0x01` | `STATUS_IMU2_OK` en Master / `STATUS_IMU1_OK` en Slave | IMU del Slave válida. |
| `0x02` | `STATUS_RS485_OK` | Lectura RS-485 válida. |
| `0x04` | `STATUS_WATER_SIMULATED` | Nivel simulado por `WATER_SENSOR_TEST_MODE`. |

## Protocolo auxiliar de telemetría local

[`network_protocol.h`](network_protocol.h) y
[`network_client.h`](network_client.h) se compilan en MasterEsp y SlaveEsp.
Los clientes se ejecutan además del intercambio ESP-NOW:

- Operan en modo estación y buscan el SSID `Cisterna_LTR_AP` durante hasta
  10 segundos.
- Si obtienen conexión, envían datagramas UDP a `192.168.4.1:5000`; el
  intervalo inicial de reporte es de 2 segundos.
- Escuchan en el mismo puerto comandos para variar el intervalo, habilitar
  reportes, solicitar ahorro de energía y actualizar la configuración del
  tanque.
- La falta del servicio receptor se registra como timeout y no detiene
  ESP-NOW. El receptor UDP no está incluido en este repositorio.

El datagrama contiene un byte de encabezado, un byte de comando, un byte con
la longitud, hasta 64 bytes de contenido y un byte de CRC-8 calculado como XOR.
Los encabezados distinguen los reportes de nodo (`0x7A`) de los comandos
entrantes (`0x3A`). Los comandos definidos incluyen estado (`0xB6`), tasa de
reporte (`0x18`), habilitación (`0x4C`), suspensión (`0x9E`) y configuración
de tanque (`0x2D`), además de su confirmación (`0x2E`).

`network_status_payload_t` contiene el identificador de nodo, banderas,
mediciones de estado y nivel de riesgo. `network_tank_config_payload_t`
transporta parámetros de tanque versionados; cada nodo valida y aplica el
subconjunto implementado en su firmware. Los formatos, versiones y comandos
deben cambiarse de forma compatible con ambos clientes y con cualquier
receptor desplegado por separado.

## Mantenimiento

- No cambiar `packed`, tipos, orden ni unidades sin actualizar emisor y
  receptor.
- Conservar las comprobaciones de tamaño en compilación y recepción.
- Para diagnosticar la operación principal, comprobar ESP-NOW en canal 1 por
  separado de la disponibilidad del servicio UDP auxiliar.
- No guardar contraseñas de red ni otras credenciales en documentación o Git.
