# Prueba SPI con tres BNO085

Proyecto ESP-IDF en C para consultar tres BNO085 por un bus SPI2 compartido,
servir sus eventos SH-2 y presentar ángulos, aceleración media y un LTR
experimental por UART. La aplicación solicita reportes de orientación y
aceleración cada 10 ms. El carácter `t` solicita tare a los tres sensores.

## Hardware y pines

Placa ESP32-S3; señales comunes del bus SPI2:

| Señal | GPIO |
|---|---:|
| MISO | 13 |
| MOSI | 11 |
| SCLK | 12 |

| Sensor | CS | HINT | RESET |
|---|---:|---:|---:|
| Cabina | 10 | 4 | 5 |
| Tanque izquierdo | 9 | 6 | 7 |
| Tanque derecho | 14 | 15 | 16 |

Conecta cada línea CS/HINT/RESET al sensor correspondiente y configura los
breakouts en modo SPI. Comprueba alimentación, tierra común y que las señales
no estén ya asignadas a otro periférico.

## Compilar

El componente principal requiere `sh2`; asegúrate de que esa dependencia esté
instalada y visible para ESP-IDF antes de compilar.

```powershell
Set-Location '.\sensores\IMU\Prueba lectura en C'
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El código está en [`main/main.c`](main/main.c). El cálculo LTR y las
asignaciones físicas son experimentales; valida orientación y calibración en
banco.
