# Cistable: supervisión de estabilidad para vehículos cisterna

Este repositorio reúne firmware, hardware, documentación y pruebas para el
sistema de supervisión de una cisterna. El firmware de producción está
organizado en [`firmware/VF/`](firmware/VF/); las pruebas exploratorias y los
registros históricos se conservan por separado y no deben confundirse con el
producto activo.

## Firmware activo

Los proyectos de producción se desarrollan con **ESP-IDF 5.5.2**:

- [`MasterEsp`](firmware/VF/MasterEsp/): nodo de cabina ESP32-S3; integra IMU,
  GPS, pantalla y recepción ESP-NOW.
- [`SlaveEsp`](firmware/VF/SlaveEsp/): nodo de cisterna ESP32-S3; lee la IMU y
  el sensor de nivel mediante RS-485/Modbus RTU y transmite por ESP-NOW.
- [`ApEsp`](firmware/VF/ApEsp/): punto de acceso y servicio de telemetría.
- [`shared`](firmware/VF/shared/): protocolo y estructuras de red compartidas.

El paquete rápido entre los nodos Master y Slave es `TankPayload`, una
estructura empaquetada de **17 bytes**. El cableado, los estados de sensores y
las limitaciones actuales se documentan en los README de cada proyecto.

## Organización

| Carpeta | Contenido |
|---|---|
| [`firmware/`](firmware/) | Proyectos ESP-IDF. Solo `firmware/VF/` contiene la línea activa. |
| [`pruebas/`](pruebas/) | Ensayos de dispositivos, comunicaciones, prototipos archivados y evidencias. |
| [`sensores/`](sensores/) | Índice que apunta a los prototipos de sensores reubicados. |
| [`hardware/`](hardware/) | Diagramas y conexiones de los nodos. |
| [`docs/`](docs/) | Arquitectura, protocolos, decisiones y guía de trabajo. |
| [`configuracion-local/`](configuracion-local/) | Orientación sobre ajustes locales; no guardar secretos en Git. |

## Compilación

Cada aplicación ESP-IDF se compila desde su propia carpeta con el entorno
correspondiente habilitado. Por ejemplo, para el nodo de cabina:

```powershell
Set-Location .\firmware\VF\MasterEsp
idf.py set-target esp32s3
idf.py build
```

Consulta [`firmware/README.md`](firmware/README.md) y el README de la aplicación
antes de compilar o conectar hardware. La lógica de riesgo no está certificada
como sistema de seguridad funcional; los resultados requieren validación
experimental antes de cualquier uso operativo.
