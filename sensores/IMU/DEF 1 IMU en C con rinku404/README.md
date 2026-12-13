# BNO085 por I2C: prueba de una IMU en C

Proyecto ESP-IDF en C para inicializar una BNO085, leer orientación y
aceleración lineal, calcular un LTR experimental e imprimir las muestras por el
monitor serie. Solicita reportes cada 10 ms y permite pedir una puesta a cero
enviando `t` por la terminal.

## Hardware y pines

| Señal BNO085 | ESP32-S3 |
|---|---:|
| SDA | GPIO6 |
| SCL | GPIO7 |
| INT | GPIO5 |
| RESET | GPIO4 |
| Dirección I2C | `0x4A` o `0x4B` |

El bus I2C se configura a **400 kHz** con pull-ups internos habilitados.
Verifica el modo I2C del breakout, su alimentación de 3,3 V y los pull-ups
externos requeridos por el módulo.

## Dependencia y compilación

El manifiesto de `main/` declara `rinku404/bno085` versión `1.0.2`; ESP-IDF
Component Manager debe poder resolverla. Desde la raíz del repositorio:

```powershell
Set-Location '.\sensores\IMU\DEF 1 IMU en C con rinku404'
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El registro serie informa la orientación, aceleración lateral y LTR. El
resultado depende del montaje, la orientación y los parámetros físicos
provisionales del código; no es una medición de seguridad funcional.
