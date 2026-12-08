# IMU frontal de MasterEsp

Este módulo adapta el driver compartido `imu_bno085` para iniciar la BNO085
frontal del nodo Master y copiar su muestra más reciente. No calcula LTR ni
realiza el tare; `main/main.c` consume los datos para la fusión GPS/IMU y el
cálculo de telemetría.

## Conexiones activas

La BNO085 utiliza un bus SPI independiente, `SPI3_HOST`, a 3 MHz:

| Señal | GPIO |
|---|---:|
| MOSI | 6 |
| MISO | 7 |
| SCLK | 5 |
| CS | 4 |
| INT/HINT | 15 |
| RESET | 16 |

Conecta `PS0` y `PS1` a nivel alto para seleccionar SPI. Estos pines
corresponden al cableado activo en
[`imu_module.cpp`](imu_module.cpp), no a los pines comentados de pruebas
anteriores.

## Funcionamiento

- `imu_module_start()` crea el mutex del módulo, configura el bus y arranca el
  driver BNO085.
- El periodo de reporte configurado es **20 ms** (50 Hz); el servicio del
  driver se ejecuta cada **2 ms**.
- `imu_module_get_sample()` devuelve una copia protegida de la última muestra,
  que contiene orientación, aceleración lineal y velocidad angular cuando
  están disponibles.
- El módulo publica datos; la lógica de LTR y las decisiones de presentación
  pertenecen a los módulos de cálculo y a `main/main.c`.

El proyecto utiliza ESP-IDF **5.5.2**. Al cambiar un GPIO o el periodo,
actualiza el cableado, recompila y valida la muestra en los logs antes de
probar el cálculo de riesgo.
