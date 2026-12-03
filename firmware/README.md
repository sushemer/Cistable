# Firmware

## Línea de producción

Los únicos proyectos activos de producción están en [`VF/`](VF/) y se
mantienen con **ESP-IDF 5.5.2**:

- [`VF/MasterEsp/`](VF/MasterEsp/): ESP32-S3 de cabina. Integra la BNO085
  frontal, GPS6MV2, pantalla ST7796S/LVGL y recepción ESP-NOW.
- [`VF/SlaveEsp/`](VF/SlaveEsp/): ESP32-S3 de cisterna. Integra la BNO08x,
  lector RS-485/Modbus RTU, relé del sensor y transmisión ESP-NOW.
- [`VF/ApEsp/`](VF/ApEsp/): punto de acceso, API HTTP y recepción UDP.
- [`VF/shared/`](VF/shared/): cabeceras compartidas por los nodos.

Master y Slave comparten el formato binario `TankPayload` de 17 bytes. Cualquier
cambio en campos, orden o tipos requiere actualizar ambos extremos y comprobar
su tamaño.

## Prototipos anteriores

Las carpetas restantes de este directorio corresponden a experimentos,
componentes reutilizables o versiones anteriores. No son el punto de entrada
del firmware activo. Se conservan para consulta y pruebas; no se eliminan ni se
deben mezclar con la línea `VF/` sin revisar sus dependencias.

Para compilar, abre una terminal con ESP-IDF configurado, entra en la carpeta
del proyecto deseado y ejecuta:

```powershell
idf.py set-target esp32s3
idf.py build
```

La selección del destino puede variar entre prototipos. Consulta siempre el
README de la aplicación concreta. La configuración de red y credenciales debe
mantenerse fuera del repositorio.
