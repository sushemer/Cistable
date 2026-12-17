# Módulos de MasterEsp

La aplicación de producción se orquesta desde
[`main.c`](../main.c): `app_main()` prepara los periféricos y crea las
tareas; las tareas de sensores y GUI actualizan la telemetría y la interfaz.
No existe una salida periódica `MASTERDATA` como contrato del firmware actual.
La documentación de funciones y ajustes de la aplicación está en
[`main/`](../).

| Módulo | Responsabilidad |
|---|---|
| [`imu/`](imu/) | Inicio de la BNO085 frontal por SPI3 y acceso a sus muestras. |
| [`gps/`](gps/) | UART, análisis NMEA, validación y fusión experimental de velocidad GPS/IMU. |
| [`display/`](display/) | Puerto ST7796S/LVGL e interfaz visual de riesgo. |
| [`ltr/`](ltr/) | Cálculo estático/dinámico de LTR, peralte y aceleración lateral segura. |
| [`pendulum/`](pendulum/) | Estimación de inercias y modelo de oleaje lateral/longitudinal. |

`main/main.c` recibe `RearSensorPayload` de 65 bytes por ESP-NOW, cuyo cuerpo
conserva el `TankPayload` de 17 bytes. Combina las muestras locales y remotas,
calcula el riesgo y devuelve `DiagnosticPayload` de 250 bytes y
`CalibrationPayload` de 76 bytes al Slave. El diagnóstico contiene el resumen
`MasterTelemetryPayload` de 46 bytes. Los formatos están en `firmware/shared/`.
Los módulos mantienen sus interfaces y estado local; el código de cálculo y
coordinación sigue siendo responsabilidad de la aplicación principal.
