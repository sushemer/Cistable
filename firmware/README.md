# Firmware de producción — VF

Esta carpeta agrupa las aplicaciones activas del sistema, desarrolladas con
**ESP-IDF 5.5.2**:

- [`MasterEsp/`](MasterEsp/README.md): nodo de cabina ESP32-S3.
- [`SlaveEsp/`](SlaveEsp/README.md): nodo de cisterna ESP32-S3.
- [`ApEsp/`](ApEsp/README.md): punto de acceso y servicio de telemetría.
- [`shared/`](shared/): estructuras y protocolo compartidos de red.

Master y Slave intercambian por ESP-NOW `TankPayload`, una estructura binaria
empaquetada de 17 bytes. Slave lee el nivel del tanque por RS-485/Modbus RTU.
Consulta [`../../docs/protocolos/`](../../docs/protocolos/README.md) y
[`../../hardware/`](../../hardware/README.md) antes de cambiar el protocolo o
el cableado.

Cada proyecto se compila por separado desde su propia carpeta. No compartas
archivos generados de `build/` ni mezcles configuraciones de distintas placas.
