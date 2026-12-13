# Hardware

Esta sección reúne el mapa de conexiones de producción y los datos físicos y
eléctricos de referencia recopilados para la unidad. Las medidas de la planilla
son valores de diseño iniciales: confirma dimensiones, puntos de montaje y
alimentación en el camión concreto antes de fabricar soportes o instalar
cableado.

## Unidad y cisterna de referencia

Los documentos de referencia identifican la unidad como **Navistar MV607
SBA**, con sistema eléctrico nominal de **12 V**. La hoja `Medidas/Fire
Car.xlsx` registra:

| Parámetro | Medida registrada |
|---|---:|
| Capacidad de la cisterna | 1.200–1.500 L |
| Diámetro de la cisterna | 220 cm |
| Altura de la cisterna | 124 cm |
| Largo de la cisterna | 304 cm |
| Distancia entre ejes del camión | 392 cm |

Estas medidas describen la unidad de referencia y no deben extrapolarse a otra
serie de camión o tanque sin volver a medir.

## Criterios de alimentación y cableado

La alimentación disponible es de **12 V CC**. La propuesta de diseño usa
reguladores Buck automotrices para obtener los rieles de **5 V y 3,3 V**
requeridos por los nodos y periféricos. Confirma la corriente de salida, margen
térmico, protección contra transitorios, fusible y aislamiento del convertidor
elegido antes de instalarlo; la documentación de referencia no demuestra por
sí sola qué componente está montado actualmente.

| Uso | Selección de referencia | Consideraciones |
|---|---|---|
| Alimentación principal a los nodos | Cobre automotriz multifilar **14 AWG** | Recorrido previsto de **6–8 m**; dimensionar considerando ida y retorno, corriente real, caída de tensión, fusible y conectores. |
| Señal RS-485 fuera del gabinete | Par trenzado apantallado **22 AWG**, impedancia característica **100–120 Ω** | Separarlo de conductores de potencia y fuentes de ruido; resolver blindaje y terminación según la topología física. |
| Sensor de nivel QDY30A | RS-485/Modbus RTU hacia SlaveEsp | Mantener el tramo del sensor protegido y separado del enlace inter-nodo; el enlace Master–Slave es ESP-NOW, no RS-485 bajo el chasis. |

El 22 AWG para señales no sustituye al alimentador principal de 14 AWG. Para
la alimentación del QDY30A, la referencia recomienda revisar primero el cable
incluido por el fabricante. El calibre final debe validarse con la corriente,
longitud y condiciones reales del montaje.

## Mapa resumido de pines de producción

### MasterEsp — ESP32-S3

| Periférico | Señal | GPIO |
|---|---|---:|
| SPI2 compartido / LCD | SCLK / MOSI / MISO / CS | 12 / 11 / 13 / 10 |
| LCD ST7796S | DC / RST | 9 / 8 |
| Botón de selección | Entrada activa en bajo, pull-up | 1 |
| BNO085 frontal, SPI3 | MOSI / MISO / SCLK / CS | 6 / 7 / 5 / 4 |
| BNO085 frontal | INT / RESET | 15 / 16 |
| GPS6MV2, UART2 | RX del ESP32 | 18 |

El GPS está configurado a 9600 baudios; el TX del ESP32 no se usa. Consulta
[`firmware/MasterEsp/README.md`](../firmware/MasterEsp).

### SlaveEsp — ESP32 clásico (`esp32`)

El `sdkconfig` activo de `firmware/SlaveEsp/` selecciona ESP32 clásico.
`main/main.cpp` conserva un bloque alternativo comentado para ESP32-S3; esos
pines no son los que usa la compilación vigente.

| Periférico | Señal | GPIO |
|---|---|---:|
| BNO08x, SPI2 | MOSI / MISO / SCLK | 33 / 25 / 26 |
| BNO08x | CS / HINT / RST | 32 / 22 / 23 |
| microSD de calibración, SPI3 | MISO / MOSI / SCLK / CS | 13 / 12 / 14 / 19 |
| RS-485, UART2 | TX / RX | 17 / 18 |
| Relé del sensor de nivel | Control activo en nivel alto | 4 |

La BNO08x usa `SPI2_HOST` y la microSD `SPI3_HOST`, a 4 MHz para la tarjeta.
RS-485/Modbus RTU usa `UART2`, 9600 baudios, 8N1, dirección 1 y lectura del
registro `0x0004`. Consulta
[`firmware/SlaveEsp/README.md`](../firmware/SlaveEsp).

## Diagramas y antecedentes

- [`conexiones/`](conexiones): diagramas actuales de conexión Master
  y Slave.
- [`diagramas/`](diagramas): índice para esquemas físicos.
- [`docs/arquitectura/`](../docs/arquitectura): diagramas de
  antecedentes, marcados con sus diferencias respecto de la implementación.
- [`docs/decisiones/`](../docs/decisiones): justificación y estado
  de los criterios de hardware.

Los valores de GPIO anteriores corresponden al firmware de producción; no
uses los pinouts preliminares incluidos en los materiales históricos.
