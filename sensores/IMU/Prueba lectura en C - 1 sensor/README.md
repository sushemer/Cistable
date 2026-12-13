# Prueba SPI con una BNO085

Proyecto ESP-IDF en C para consultar una sola BNO085 por SPI2, obtener
orientación y aceleración lineal, calcular un LTR experimental y emitir datos
por UART. La aplicación solicita reportes cada 10 ms y acepta `t` para pedir
tare.

## Hardware y pines

Placa ESP32-S3 y bus SPI2:

| Señal | GPIO |
|---|---:|
| MISO | 19 |
| MOSI | 18 |
| SCLK | 15 |
| CS | 22 |
| HINT | 23 |
| RESET | 5 |

Usa una BNO085 configurada en modo SPI. Verifica alimentación, GND común y
compatibilidad de niveles lógicos antes de encender.

## Compilar

El CMake declara el componente `sh2`; instálalo o configúralo en el entorno de
ESP-IDF para que el proyecto pueda resolverlo.

```powershell
Set-Location '.\sensores\IMU\Prueba lectura en C - 1 sensor'
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El código fuente está en [`main/main.c`](main/main.c). La frecuencia de
reporte configurada y el LTR son valores de prueba, no una caracterización
certificada del sensor o del vehículo.
