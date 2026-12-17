# Firmware de producción

Esta carpeta agrupa las aplicaciones activas del sistema, desarrolladas con
**ESP-IDF 5.5.2**:

- [`MasterEsp/`](MasterEsp): nodo de cabina ESP32-S3.
- [`SlaveEsp/`](SlaveEsp): nodo trasero con objetivo ESP32 clásico
  (`esp32` en su `sdkconfig` actual), agua configurable y microSD opcional.
- [`shared/`](shared/): estructuras ESP-NOW y protocolo del servicio auxiliar
  de telemetría local por UDP.

Master y Slave intercambian por ESP-NOW, canal 1, sensores de 65 bytes,
diagnóstico de 250 bytes y calibración de 76 bytes. El perfil actual asume
agua al 100% sin sensor/relé. Ambos proyectos también inician un
cliente Wi-Fi/UDP auxiliar hacia un servicio local configurado; si ese servicio
no está disponible, el firmware registra el timeout y conserva el enlace
ESP-NOW. El repositorio no incluye ese servicio receptor. Consulta
[`../docs/protocolos/`](../docs/protocolos/) y
[`../hardware/`](../hardware) antes de cambiar el protocolo o
el cableado.

El pinout de ambos equipos sigue pendiente. Consultar los README de cada nodo.

El registro actual utiliza el [monitor serial](../tools/analisis_serial/)
del nodo conectado a la laptop. La microSD queda deshabilitada por defecto;
la captura se guarda en `.log` y CSV, y se convierte en Excel con resumen y gráficas.

Cada proyecto se compila por separado desde su propia carpeta. No compartas
archivos generados de `build/` ni mezcles configuraciones de distintas placas.

En cada proyecto, `idf.py menuconfig` → **Cistable: hardware y comunicación**
configura GPIO, MAC, SPI, periodos, agua y relé; Slave también ofrece microSD.
Master conserva **Cisterna LTR** para el modelo, sensibilidad, GPS y pantalla.
Los antiguos `.h` locales de pines ya no se cargan. Cada proyecto conserva su
propio `sdkconfig`.
