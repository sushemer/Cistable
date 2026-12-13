# Firmware de producción

Esta carpeta agrupa las aplicaciones activas del sistema, desarrolladas con
**ESP-IDF 5.5.2**:

- [`MasterEsp/`](MasterEsp): nodo de cabina ESP32-S3.
- [`SlaveEsp/`](SlaveEsp): nodo de cisterna; el `sdkconfig` vigente selecciona
  ESP32 clásico.
- [`shared/`](shared/): estructuras ESP-NOW y protocolo del servicio auxiliar
  de telemetría local por UDP.

Master y Slave intercambian por ESP-NOW, en el canal 1, un `TankPayload`
empaquetado de 17 bytes y telemetría de respuesta de 46 bytes. Slave lee el
nivel del tanque por RS-485/Modbus RTU. Ambos proyectos también inician un
cliente Wi-Fi/UDP auxiliar hacia un servicio local configurado; si ese servicio
no está disponible, el firmware registra el timeout y conserva el enlace
ESP-NOW. El repositorio no incluye ese servicio receptor. Consulta
[`../docs/protocolos/`](../docs/protocolos/) y
[`../hardware/`](../hardware) antes de cambiar el protocolo o
el cableado.

Cada proyecto se compila por separado desde su propia carpeta. No compartas
archivos generados de `build/` ni mezcles configuraciones de distintas placas.
