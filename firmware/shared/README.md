# Interfaces y tipos compartidos

Esta carpeta contiene los formatos binarios usados por los dos proyectos de
producción y por el servicio local auxiliar. Los mensajes ESP-NOW son el
protocolo principal entre MasterEsp y SlaveEsp; el protocolo UDP es una ruta
adicional que sigue compilada y está activa por defecto en ambos proyectos.

[`Kconfig.node`](Kconfig.node) define el menú de hardware y comunicación de ambas
aplicaciones; [`node_runtime_config.h`](node_runtime_config.h) aporta el mapeo,
defaults para PC y comprobaciones de rangos/combinaciones. La
[documentación de ambos nodos](../README.md) explica
GPIO, MAC, periodos, agua/relé y microSD.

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
| 44 | `current_risk_state`: verde `0`, amarillo `1`, rojo `2`, desconocido `3`. |
| 45 | `sensor_quality`: bits 0–3 indican IMU del Master, IMU del Slave, GPS y nivel de agua válidos. |

Este resumen se conserva dentro de `DiagnosticPayload` v1, definido en
[`diagnostic_payload.h`](diagnostic_payload.h). El retorno actual mide **250
bytes**, con magic/versión/tamaño, arranque/secuencia/tiempo relativo del Master,
IMU frontal, GPS y resultados individuales, banderas y estados de tare.

El Slave valida MAC, longitud y cabecera antes de encolarlo. Acepta también
46 bytes antiguos, marcados como `legacy=1`. El Slave anterior no acepta los
250 bytes: actualizar ambos firmwares. `MASTER_RISK_UNKNOWN=3` representa
calibración pendiente o entradas incompletas; no se interpreta como verde.

[`startup_calibration.h`](startup_calibration.h) implementa la ventana estable
de tres segundos por defecto, ajustable en menuconfig; [`risk_status.h`](risk_status.h), la política común a pantalla
y CSV; [`recording_session.cpp`](recording_session.cpp), el CSV único por
sesión con filas identificadas por componente. La fecha GPS no condiciona el guardado. Véase la
[documentación del Slave](../SlaveEsp/README.md).

## Muestra de sensores ESP-NOW

[`rear_sensor_payload.h`](rear_sensor_payload.h) define el paquete versionado
`RearSensorPayload` de **65 bytes**, con boot, secuencia, aceleración XYZ y
relojes de envío/lectura. Incluye el cuerpo `TankPayload` de **17 bytes**:
cuatro `float` de 32 bits (`roll_1`, `pitch_1`, `ay_1`, `water_level`) y un
byte `sensor_status_flags`. Los dos extremos deben mantener el mismo orden,
unidades y empaquetado. Sus banderas son:

| Máscara | Símbolo | Significado |
|---:|---|---|
| `0x01` | `STATUS_IMU2_OK` en Master / `STATUS_IMU1_OK` en Slave | IMU del Slave válida. |
| `0x02` | `STATUS_RS485_OK` | Nivel de agua válido. En modos fijos también se activa; el nombre histórico no demuestra una lectura física RS-485. |
| `0x04` | `STATUS_WATER_SIMULATED` | Nivel de banco o lleno supuesto; se activa en los modos 1 y 3. |
| `0x08` | `STATUS_WATER_FIXED_FULL` | Lleno supuesto; el Master usa su propia escala completa. |

[`calibration_payload.h`](calibration_payload.h) añade el retorno de 76 bytes
con épocas, motivos, muestras, duración y ceros. Se registra en las filas
`CALIBRACION` del CSV de sesión. El diagnóstico de 250 bytes conserva su tamaño.

## Protocolo auxiliar de telemetría local

[`network_protocol.h`](network_protocol.h) y
[`network_client.h`](network_client.h) se compilan en MasterEsp y SlaveEsp.
Los clientes se ejecutan por defecto además del intercambio ESP-NOW; pueden
desactivarse en menuconfig:

- Operan en modo estación y buscan el SSID `Cisterna_LTR_AP` durante hasta
  10 segundos por intento, solo en el canal configurado, 1 por defecto;
  reintentan tras 30 s sin AP/IP.
- Si obtienen conexión, envían datagramas UDP a `192.168.4.1:5000`; el
  intervalo inicial de reporte es de 2 segundos. SSID, contraseña, canal,
  puerto e intervalo son configurables. La IP de destino sigue fija en
  `192.168.4.1`; no se obtiene automáticamente del gateway.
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
- Para diagnosticar la operación principal, comprobar ESP-NOW en el canal configurado por
  separado de la disponibilidad del servicio UDP auxiliar.
- No guardar contraseñas de red ni otras credenciales en documentación o Git.

Cada nodo conserva su cliente de red y su búsqueda inicial del AP. SSID,
contraseña, canal e intervalo se ajustan desde menuconfig; la red auxiliar
puede deshabilitarse. El riesgo UDP del Master conserva el estado usado en
pantalla/SD; el Slave reporta riesgo desconocido (3), porque no calcula LTR localmente.
