# Módulos de MasterEsp

Los módulos están en esta carpeta y se registran en
[`../CMakeLists.txt`](../CMakeLists.txt). `main.c` coordina servicios y tareas;
cada módulo encapsula una interfaz de hardware o un cálculo.

| Directorio | Responsabilidad |
|---|---|
| [`imu/`](imu/) | BNO085 frontal por SPI3; publica muestras tipadas. |
| [`gps/`](gps/) | GPS6MV2 por UART2, análisis NMEA y validación de datos. |
| [`ltr/`](ltr/) | Cálculos de LTR y variables asociadas al riesgo. |
| [`pendulum/`](pendulum/) | Modelo de movimiento del líquido usado por la telemetría. |
| [`display/`](display/README.md) | Pantalla ST7796S, puerto LVGL e interfaz. |

El estado compartido y el flujo de recepción ESP-NOW se coordinan desde
`main.c`; las muestras de sensores no deben tratarse como fusionadas si el
código no realiza esa operación. El firmware activo se prueba con
**ESP-IDF 5.5.2**.
