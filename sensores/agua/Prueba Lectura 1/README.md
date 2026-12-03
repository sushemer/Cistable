# Captura RS-485 del QDY30A: registro 0x0000

Esta prueba ESP-IDF configura UART2 en modo RS-485 semidúplex y envía una
solicitud Modbus RTU de función `0x03` a la dirección `1`, registro `0x0000`,
9600 baudios, 8N1. El monitor serie presenta la trama recibida y el nivel
crudo; este código no debe confundirse con las pruebas que consultan el
registro `0x0004`.

## Hardware y pines

- ESP32-S3 y transceptor RS-485 compatible con lógica de 3,3 V.
- TX GPIO17 hacia DI del transceptor.
- RX GPIO16 desde RO.
- RTS GPIO18 a DE y `/RE` unidos, para control de dirección por UART.
- GND común entre ESP32-S3 y transceptor.

Confirma en la hoja de datos del sensor qué registro es válido. No conectes un
MAX485 de salida lógica de 5 V directamente al ESP32-S3 sin comprobar la
compatibilidad eléctrica.

## Compilar y cargar

```powershell
Set-Location '.\sensores\agua\Prueba Lectura 1'
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El código está en [`main/main.c`](main/main.c); el resultado es una captura
experimental, no una conversión calibrada a unidades físicas.
