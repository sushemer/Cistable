# Cistable: supervisión de estabilidad para vehículos cisterna

Este repositorio reúne firmware, hardware, documentación y pruebas para el
sistema de supervisión de una cisterna. Los proyectos de producción están
directamente en [`firmware/`](firmware/); las pruebas individuales de sensores
y los registros de ensayos se conservan en sus respectivas carpetas.

## Firmware activo

Los proyectos de producción se desarrollan con **ESP-IDF 5.5.2**:

- [`MasterEsp`](firmware/MasterEsp/README.md): nodo de cabina ESP32-S3; integra
  IMU, GPS, pantalla y recepción ESP-NOW.
- [`SlaveEsp`](firmware/SlaveEsp/README.md): nodo de cisterna ESP32-S3; lee la
  IMU y el sensor de nivel mediante RS-485/Modbus RTU y transmite por ESP-NOW.
- [`ApEsp`](firmware/ApEsp/README.md): punto de acceso y servicio de
  telemetría.
- [`shared`](firmware/shared/README.md): protocolo y estructuras de red
  compartidas.

El paquete entre los nodos Master y Slave es `TankPayload`, una estructura
empaquetada de **17 bytes**. El cableado, los estados de sensores y las
limitaciones actuales se documentan en los README de cada proyecto.

## Organización

| Carpeta | Contenido |
|---|---|
| [`firmware/`](firmware/README.md) | Proyectos ESP-IDF activos: MasterEsp, SlaveEsp, ApEsp y shared. |
| [`sensores/`](sensores/README.md) | Proyectos independientes para probar agua, GPS e IMU. |
| [`pruebas/`](pruebas/README.md) | Ensayos de dispositivos, comunicaciones y evidencias. |
| [`hardware/`](hardware/README.md) | Diagramas y conexiones de los nodos. |
| [`docs/`](docs/README.md) | Arquitectura, protocolos, decisiones y guía de trabajo. |
| [`configuracion-local/`](configuracion-local/README.md) | Orientación sobre ajustes locales; no guardar secretos en Git. |

## Compilación

Cada aplicación ESP-IDF se compila desde su propia carpeta con el entorno
correspondiente habilitado. Por ejemplo, para el nodo de cabina:

```powershell
Set-Location .\firmware\MasterEsp
idf.py set-target esp32s3
idf.py build
```

Consulta [`firmware/README.md`](firmware/README.md) y el README de la aplicación
antes de compilar o conectar hardware. La lógica de riesgo no está certificada
como sistema de seguridad funcional; los resultados requieren validación
experimental antes de cualquier uso operativo.
