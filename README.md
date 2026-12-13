# Cistable: supervisión de estabilidad para vehículos cisterna

Este repositorio reúne firmware, hardware, documentación y pruebas para el
sistema de supervisión de una cisterna. Los proyectos de producción están
directamente en [`firmware/`](firmware/); las pruebas individuales de sensores
y los registros de ensayos se conservan en sus respectivas carpetas.

## Firmware activo

Los proyectos de producción se desarrollan con **ESP-IDF 5.5.2**:

- [`MasterEsp`](firmware/MasterEsp/): nodo de cabina ESP32-S3; integra
  IMU, GPS, pantalla y recepción ESP-NOW.
- [`SlaveEsp`](firmware/SlaveEsp/): nodo de cisterna; el `sdkconfig` actual
  selecciona ESP32 clásico. Lee la IMU y el sensor de nivel por RS-485/Modbus
  RTU y transmite por ESP-NOW.
- [`shared`](firmware/shared/): estructuras compartidas para ESP-NOW y para
  el servicio auxiliar de telemetría UDP.

El enlace principal entre Master y Slave es ESP-NOW en el canal 1. El paquete
de sensores `TankPayload` mide **17 bytes** y la respuesta de telemetría del
Master mide **46 bytes**. El código también conserva un cliente Wi-Fi/UDP
auxiliar que busca un servicio local; no es necesario para el intercambio
ESP-NOW ni para el cálculo local. No hay un firmware servidor de ese servicio
en este repositorio. El cableado, los estados de sensores y las limitaciones
actuales se documentan en los README de cada proyecto.

## Organización

| Carpeta | Contenido |
|---|---|
| [`firmware/`](firmware/) | Proyectos ESP-IDF activos: MasterEsp, SlaveEsp y tipos compartidos. |
| [`sensores/`](sensores/) | Proyectos independientes para probar agua, GPS e IMU. |
| [`pruebas/`](pruebas/) | Ensayos de dispositivos, comunicaciones y evidencias. |
| [`hardware/`](hardware/) | Diagramas y conexiones de los nodos. |
| [`docs/`](docs/) | Arquitectura, protocolos, decisiones y guía de trabajo. |
| [`configuracion-local/`](configuracion-local/) | Orientación sobre ajustes locales; no guardar secretos en Git. |

## Compilación

Cada aplicación ESP-IDF se compila desde su propia carpeta con el entorno
correspondiente habilitado. Por ejemplo, para el nodo de cabina:

```powershell
Set-Location .\firmware\MasterEsp
idf.py set-target esp32s3
idf.py build
```

Consulta [`firmware/README.md`](firmware/) y el README de la aplicación
antes de compilar o conectar hardware. La lógica de riesgo no está certificada
como sistema de seguridad funcional; los resultados requieren validación
experimental antes de cualquier uso operativo.
