# Pruebas individuales de IMU BNO085

Los proyectos de esta carpeta permiten probar una o varias BNO085 con ESP-IDF
sin iniciar el firmware completo del vehículo. Las conexiones y los
transportes son distintos entre proyectos; no combines sus pinouts.

| Proyecto | Prueba |
|---|---|
| [`DEF 1 IMU en C con rinku404/README.md`](DEF%201%20IMU%20en%20C%20con%20rinku404/README.md) | Una BNO085 por I2C; orientación, aceleración y cálculo LTR experimental. |
| [`Prueba lectura en C/README.md`](Prueba%20lectura%20en%20C/README.md) | Tres BNO085 compartiendo SPI2 con CS, HINT y RESET independientes. |
| [`Prueba lectura en C - 1 sensor/README.md`](Prueba%20lectura%20en%20C%20-%201%20sensor/README.md) | Una BNO085 por SPI2 y salida de telemetría/LTR. |
| [`DEF 1 IMU en C++ con Adafruit/README.md`](DEF%201%20IMU%20en%20C%2B%2B%20con%20Adafruit/README.md) | Prototipo C++ con tres sensores; consulta su README para dependencias y pinout propios. |
| [`Pruebas1/README.md`](Pruebas1/README.md) | Variante C++ experimental. |

Las guías de proyecto detallan los pines definidos en el código y los comandos
para compilar. La frecuencia solicitada por el firmware no garantiza que el
sensor entregue todas las muestras; verifica el log serie y la configuración
física de SPI/I2C.

Antes de ejecutar una prueba:

1. Conecta GND común y usa 3,3 V salvo que la placa del sensor indique otra
   cosa.
2. Configura PS0/PS1 y la dirección I2C o el modo SPI según el proyecto.
3. Evita conectar varias IMU con direcciones I2C duplicadas al mismo bus.
4. Compila cada proyecto desde su propia carpeta con el entorno ESP-IDF activo.

Estos prototipos son pruebas de banco. Sus cálculos y umbrales no constituyen
una medida certificada de estabilidad ni sustituyen la configuración de
producción documentada en [`firmware/MasterEsp/`](../../firmware/MasterEsp/README.md)
y [`firmware/SlaveEsp/`](../../firmware/SlaveEsp/README.md).
