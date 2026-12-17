# IMU frontal de MasterEsp

Este módulo adapta el driver compartido `imu_bno085` para iniciar la BNO085
frontal del nodo Master y copiar su muestra más reciente. No calcula LTR ni
realiza el tare; `main/main.c` consume los datos para la fusión GPS/IMU y el
cálculo de telemetría.

## Conexiones activas

La BNO085 utiliza un bus SPI independiente, `SPI3_HOST`, a 3 MHz por defecto:

Los GPIO se precargan en **menuconfig → Cistable: hardware y comunicación →
1. Pines y cableado**: MOSI 6, MISO 7, SCLK 5, CS 4, HINT 15 y RESET 16.
Las asignaciones internas usan `NODE_IMU_MOSI/MISO/SCLK/CS/HINT/RST` y admiten
cambios desde ese menú. Conectar PS0 y PS1 para seleccionar SPI según el módulo BNO085.

## Funcionamiento

- `imu_module_start()` crea el mutex del módulo, configura el bus y arranca el
  driver BNO085.
- El periodo de reporte predeterminado es **20 ms** (50 Hz); la pausa de servicio
  del driver es **2 ms**. Ambos se ajustan en **Cistable: hardware y comunicación →
  2. IMU, periodos y pantalla**, junto con el reloj SPI y la vigencia de lecturas.
- `imu_module_get_sample()` devuelve una copia protegida de la última muestra,
  que contiene orientación, aceleración lineal y velocidad angular cuando
  están disponibles. Los flags de orientación, aceleración y giro se invalidan
  individualmente al superar 500 ms o contener valores no finitos.
- El módulo publica datos; la lógica de LTR y las decisiones de presentación
  pertenecen a los módulos de cálculo y a `main/main.c`.

El proyecto utiliza ESP-IDF **5.5.2**. Al cambiar un GPIO o el periodo,
actualiza el cableado, recompila y valida la muestra en los logs antes de
probar el cálculo de riesgo.

## API del módulo

| Función | Parámetros y retorno | Uso |
|---|---|---|
| `imu_module_start()` | Sin parámetros; devuelve `bool`. | Inicializa una sola vez el mutex SPI3 y el driver BNO085 con GPIO, frecuencia, reporte y servicio definidos en menuconfig. `false` indica fallo; Master reintenta a los 5 s. |
| `imu_module_get_sample(sample)` | Puntero de salida `imu_bno085_sample_t`; devuelve `bool`. | Copia el snapshot más reciente si hay uno disponible. Los indicadores y tiempos individuales determinan si orientación, aceleración o giroscopio siguen vigentes. |

No usar `imu_module_get_sample()` como lectura instantánea del bus: entrega
el último snapshot asíncrono. El estado/flags de la muestra identifican campos
que faltan o están vencidos.
