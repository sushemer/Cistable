# Prueba individual del GPS6MV2

Esta carpeta sirve como índice de las pruebas GPS. El proyecto instrumentado
sin IMU está en
[`pruebas/02-Dispositivos/GPS6MV2/prueba_02/`](../../pruebas/02-Dispositivos/GPS6MV2/prueba_02/README.md);
allí se conservan el firmware, los registros y el análisis.

## Conexión del receptor

La configuración del proyecto `prueba_02` usa UART2 a **9600 baudios**:

| GPS6MV2 | ESP32 |
|---|---|
| TX del GPS | RX, GPIO16 |
| RX del GPS | TX, GPIO17 (opcional si solo se reciben sentencias) |
| GND | GND común |
| VCC | Alimentación permitida por la placa del módulo GPS |

Comprueba el voltaje permitido por el módulo o su adaptador antes de conectar
VCC. Coloca la antena con vista despejada al cielo y espera a que el receptor
obtenga fix; una prueba bajo techo puede producir datos incompletos o ningún
fix.

## Compilar y observar datos

Abre el entorno ESP-IDF y ejecuta desde la raíz del repositorio:

```powershell
Set-Location .\pruebas\02-Dispositivos\GPS6MV2\prueba_02\firmware
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El proyecto no fija el objetivo de la placa en su `CMakeLists.txt`: usa
`esp32s3` para una placa ESP32-S3 o cambia el objetivo por el de la placa
conectada. Si cambias de objetivo o de ubicación después de una compilación
anterior, ejecuta `idf.py fullclean` antes de compilar.

El firmware recibe sentencias NMEA y registra estado del fix, velocidad,
número de satélites y HDOP. Para conservar recorridos, consulta el script de
registro en
[`apoyo/`](../../pruebas/02-Dispositivos/GPS6MV2/apoyo/README.md) y guarda los
resultados en la carpeta de pruebas, no en los fuentes.
