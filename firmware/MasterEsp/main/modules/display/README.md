# Pantalla e interfaz de riesgo de MasterEsp

El módulo de producción presenta en una pantalla **ST7796S de 320 × 480**
la interfaz de riesgo de volcadura construida con **LVGL**. El puerto LCD y
la interfaz están implementados en `display_port.c` e `interface.c`; el
puente que recibe GPS y telemetría está en `display_module.c`.

## Bus y pines

La pantalla usa `SPI2_HOST`, inicializado por el bus compartido de MasterEsp:

| Señal | GPIO |
|---|---:|
| SCLK | 12 |
| MOSI | 11 |
| MISO | 13 |
| CS | 10 |
| DC | 9 |
| RST | 8 |

El botón para alternar la imagen del vehículo se conecta a **GPIO 1**. Está
configurado como entrada con pull-up interno y se activa al llevarlo a nivel
bajo.

La pantalla táctil está desactivada por defecto. Su CS alternativo es GPIO 15,
que coincide con INT de la BNO085 frontal; no la habilites sin resolver antes
ese conflicto.

## Interfaz y ejecución

La pantalla indica `SEGURO`, `PRECAUCION`, `PELIGRO` o `SIN DATOS` según el
estado de sensores, el LTR medido y predicho y los riesgos de velocidad y
pitch. El botón selecciona entre las dos imágenes de vehículo disponibles.
La GUI no calcula LTR: consume `display_telemetry_t` producido por MasterEsp.

El proyecto se compila con **ESP-IDF 5.5.2**. El puerto crea la tarea LVGL
con prioridad 2 y pila de 8192 bytes; el temporizador de tick de LVGL tiene
un periodo de 2 ms. Para cambiar resolución, pines o controlador, actualiza
`display_port.c` y valida el bus SPI2 y la interfaz antes de instalar el
cableado.
