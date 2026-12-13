# Módulos de MasterEsp

La aplicación de producción se orquesta desde
[`main/main.c`](../main.c): `app_main()` prepara los periféricos y crea las
tareas; las tareas de sensores y GUI actualizan la telemetría y la interfaz.
No existe una salida periódica `MASTERDATA` como contrato del firmware actual.

| Módulo | Responsabilidad |
|---|---|
| [`imu/`](imu/) | Inicio de la BNO085 frontal por SPI3 y acceso a sus muestras. |
| [`gps/`](gps/) | UART, análisis NMEA, validación y fusión experimental de velocidad GPS/IMU. |
| [`display/`](display/) | Puerto ST7796S/LVGL e interfaz visual de riesgo. |
| [`ltr/`](ltr/) | Cálculo estático y dinámico de LTR, estimación de peralte y aceleración lateral segura. |
| [`pendulum/`](pendulum/) | Modelo del movimiento lateral y longitudinal del líquido. |

`main/main.c` recibe `TankPayload` por ESP-NOW, combina las muestras locales
y remotas, calcula el riesgo y envía `MasterTelemetryPayload` al nodo Slave.
Los módulos mantienen sus interfaces y estado local; el código de cálculo y
coordinación sigue siendo responsabilidad de la aplicación principal.
