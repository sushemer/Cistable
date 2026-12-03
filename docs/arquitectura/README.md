# Arquitectura del sistema

La solución se divide en tres aplicaciones ESP-IDF bajo
[`firmware/VF/`](../../firmware/VF/). Master y Slave realizan la adquisición
local; ApEsp ofrece la red de supervisión. La lógica común de la comunicación
con el punto de acceso reside en [`shared/`](../../firmware/VF/shared/).

```text
BNO085 frontal ─┐
GPS6MV2 ────────┼──> MasterEsp (cabina) <── ESP-NOW ── SlaveEsp (cisterna)
Pantalla ───────┘                                      ├─ BNO08x
                                                      └─ Nivel por RS-485

MasterEsp y SlaveEsp ── Wi-Fi / UDP ──> ApEsp (SoftAP, HTTP y telemetría)
```

## Responsabilidades

- **MasterEsp:** adquiere GPS e IMU frontal, recibe `TankPayload` del nodo
  trasero, calcula y muestra telemetría.
- **SlaveEsp:** adquiere la IMU trasera, controla la alimentación del sensor de
  nivel, consulta Modbus RTU y transmite el paquete de 17 bytes.
- **ApEsp:** publica la red local y recibe reportes UDP para el servicio HTTP.
- **`shared/`:** define estructuras, banderas y funciones de protocolo comunes
  para la comunicación Wi-Fi/UDP con ApEsp.

ESP-NOW entre Master y Slave y la telemetría UDP hacia ApEsp son enlaces
distintos. Sus formatos no deben confundirse. Los pines físicos y los detalles
de cada enlace se describen en [`hardware/`](../../hardware/README.md) y
[`protocolos/`](../protocolos/README.md).

Los esquemas disponibles se enumeran en
[`hardware/diagramas/`](../../hardware/diagramas/README.md) y
[`hardware/conexiones/`](../../hardware/conexiones/README.md).
