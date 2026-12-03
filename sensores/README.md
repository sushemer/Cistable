# Pruebas individuales de sensores

Aquí se mantienen proyectos ESP-IDF independientes para comprobar cada sensor
sin depender del firmware de producción ni de los demás periféricos. Cada
proyecto tiene su propio `CMakeLists.txt`, configuración y pines; revisa su
README antes de conectar la placa.

## Secciones

- [`agua/README.md`](agua/README.md): ADC de lazo 4–20 mA y varias pruebas
  QDY30A por RS-485/Modbus.
- [`GPS/README.md`](GPS/README.md): prueba aislada del GPS6MV2 y acceso al
  proyecto instrumentado.
- [`IMU/README.md`](IMU/README.md): pruebas de una o varias BNO085 por I2C o
  SPI.

## Flujo de trabajo

1. Abre una terminal con el entorno de ESP-IDF habilitado y entra en la carpeta
   del proyecto que quieras probar.
2. Verifica el modelo de ESP32, alimentación, niveles lógicos y conexiones
   indicados en el README de ese proyecto.
3. Configura el objetivo una vez para la placa, compila y carga:

   ```powershell
   idf.py set-target esp32s3
   idf.py build
   idf.py -p COMx flash monitor
   ```

4. Guarda los registros junto a la prueba correspondiente; no los confundas
   con datos de producción.

Los valores de calibración, registros Modbus y configuraciones de bus son
experimentales. Confirma la hoja de datos del sensor y el pinout del proyecto
antes de alimentarlo.
