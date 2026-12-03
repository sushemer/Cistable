# Pantalla de MasterEsp

Este módulo presenta estado y telemetría en una pantalla **ST7796S de
320 × 480** mediante **LVGL**. El puerto del controlador y el bus compartido se
implementan en [`display_port.c`](display_port.c); la interfaz y el botón se
definen en [`interface.c`](interface.c), y la integración con la telemetría en
[`display_module.c`](display_module.c).

## Conexiones

La pantalla usa `SPI2_HOST`, inicializado por
[`board_spi_pins.c`](../../board_spi_pins.c):

| Señal | GPIO |
|---|---:|
| SCLK | 12 |
| MOSI | 11 |
| MISO | 13 |
| CS | 10 |
| DC | 9 |
| RESET | 8 |

El botón de selección de vehículo está en GPIO1, con pull-up interno y activo
en nivel bajo. Los pines activos se configuran en `display_port.c` e
`interface.c`; no corresponden a los valores del ejemplo de referencia.

## Integración

El módulo consume una instantánea de GPS y `display_telemetry_t`. La interfaz
muestra un estado de riesgo basado en los datos recibidos y permite seleccionar
una de las dos siluetas incluidas en `recursos/`. La pantalla no sustituye la
validación de sensores ni certifica una condición segura.

La dependencia LVGL y el driver ST7796S se declaran en
[`../../idf_component.yml`](../../idf_component.yml) y en el CMake del
componente principal. Compila desde
[`firmware/VF/MasterEsp/`](../../../README.md) con ESP-IDF 5.5.2.
