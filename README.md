# Cistable: supervisión de estabilidad para vehículos cisterna

Este repositorio reúne firmware, hardware, documentación y pruebas para el
sistema de supervisión de una cisterna. Los proyectos de producción están
directamente en [`firmware/`](firmware/); las pruebas individuales de sensores
y los registros de ensayos se conservan en sus respectivas carpetas.

## Firmware activo

El agua es por ahora **100% supuesto**, sin sensor/relé; los GPIO y parámetros
reales del tanque siguen pendientes. La referencia de IMU no declara que
todo el sistema esté calibrado o sea seguro.

Los proyectos de producción se desarrollan con **ESP-IDF 5.5.2**:

- [`MasterEsp`](firmware/MasterEsp/): nodo de cabina ESP32-S3; integra
  IMU, GPS, pantalla y recepción ESP-NOW.
- [`SlaveEsp`](firmware/SlaveEsp/): nodo trasero con objetivo ESP32 clásico
  (`esp32` en su `sdkconfig` actual), IMU y microSD opcional.
  Usa por ahora agua fija al 100% supuesto, sin activar sensor ni relé.
- [`shared`](firmware/shared/): estructuras compartidas para ESP-NOW y para
  el servicio auxiliar de telemetría UDP.

El enlace principal entre Master y Slave es ESP-NOW en el canal 1. El paquete
trasero `RearSensorPayload` mide **65 bytes**; el diagnóstico del Master mide
**250 bytes** y su mensaje adicional de calibración **76 bytes**.
El cuerpo antiguo `TankPayload` conserva 17 bytes dentro de la trama nueva.
El código también conserva un cliente Wi-Fi/UDP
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
| [`tools/`](tools/) | Captura del monitor serial y conversión a Excel con resumen: ver [`tools/analisis_serial/`](tools/analisis_serial/). |

## Compilación

Cada aplicación ESP-IDF se compila desde su propia carpeta con el entorno
correspondiente habilitado. Por ejemplo, para el nodo de cabina:

```powershell
Set-Location .\firmware\MasterEsp
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
```

Ambos nodos tienen el menú **Cistable: hardware y comunicación** para GPIO,
MAC, periodos, agua/relé y registro; el Master conserva **Cisterna LTR**.
Las opciones se describen en los README de [Master](firmware/MasterEsp/)
y [Slave](firmware/SlaveEsp/).

Consulta [`firmware/README.md`](firmware/) y el README de la aplicación
antes de compilar o conectar hardware. La lógica de riesgo no está certificada
como sistema de seguridad funcional; los resultados requieren validación
experimental antes de cualquier uso operativo.
