# Diseño y plan de la prueba 03: GPS e IMU

## Alcance

Esta prueba registra en paralelo los datos del GPS6MV2 y una BNO085 para
estudiar su calidad y alineación temporal. Es una etapa exploratoria: no fusiona
sensores, no calcula un estado de seguridad y no activa alarmas. No se
consideran validados los umbrales de otras pruebas.

## Secuencia de trabajo

1. **Verificar cada sensor por separado.** Confirmar alimentación, enlace
   UART/SPI, frecuencia de muestreo y formato de los mensajes.
2. **Registro estático.** Mantener el equipo quieto en distintas condiciones
   de recepción GPS; registrar fix, satélites, HDOP, posición, velocidad,
   orientación, aceleración y marcas de tiempo originales.
3. **Movimiento controlado.** Repetir el registro en una trayectoria segura,
   anotando ubicación, antena, orientación de la IMU, hora y condiciones del
   cielo.
4. **Análisis posterior.** Comparar datos crudos, antigüedad de cada muestra y
   la salida combinada de 500 ms. Documentar huecos, retrasos y anomalías sin
   descartar las líneas originales.

## Evidencia y reproducibilidad

Conserva los archivos originales en las carpetas `pruebas/` y `analisis/` de
esta prueba. Usa un nombre nuevo por sesión; anota la placa, el firmware
cargado, el puerto serie y la configuración física. No abras el mismo puerto
COM simultáneamente desde el monitor ESP-IDF y el registrador.

El procedimiento concreto y las rutas de firmware/utilidades se describen en
[`README.md`](README.md). Cualquier decisión para filtrar o combinar señales
debe apoyarse en resultados repetibles y quedar registrada por separado.
