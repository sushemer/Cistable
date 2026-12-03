# Hardware

Esta sección reúne las conexiones y diagramas de los nodos activos. Antes de
cambiar cableado, contrasta estos valores con los defines del firmware y el
esquema físico de la placa.

## Mapa resumido de pines

### MasterEsp — ESP32-S3

| Periférico | Señal | GPIO |
|---|---|---:|
| SPI2 compartido / LCD | SCLK / MOSI / MISO / CS | 12 / 11 / 13 / 10 |
| LCD ST7796S | DC / RST | 9 / 8 |
| Botón de selección | Entrada activa en bajo, pull-up | 1 |
| BNO085 frontal, SPI3 | MOSI / MISO / SCLK / CS | 6 / 7 / 5 / 4 |
| BNO085 frontal | INT / RESET | 15 / 16 |
| GPS6MV2, UART2 | RX del ESP32 | 18 |

El GPS está configurado a 9600 baudios; el TX del ESP32 no se usa. La pantalla
mide 320 × 480 píxeles. La documentación detallada está en
[`firmware/VF/MasterEsp/README.md`](../firmware/VF/MasterEsp/README.md).

### SlaveEsp — ESP32-S3

| Periférico | Señal | GPIO |
|---|---|---:|
| BNO08x, SPI2 | MOSI / MISO / SCLK | 3 / 16 / 15 |
| BNO08x | CS / HINT / RESET | 10 / 11 / 12 |
| RS-485, UART2 | TX / RX | 17 / 18 |
| Relé del sensor de nivel | Control activo en nivel alto | 4 |

RS-485/Modbus RTU está configurado a 9600 baudios, 8N1, dirección 1 y lectura
del registro `0x0004`. Revisa
[`firmware/VF/SlaveEsp/README.md`](../firmware/VF/SlaveEsp/README.md) para el
protocolo y la temporización de alimentación del sensor.

## Diagramas

- [`conexiones/`](conexiones/README.md): diagramas actuales de Master y Slave.
- [`diagramas/`](diagramas/README.md): índice para esquemas de arquitectura,
  montaje y cableado complementarios.

Los pines descritos corresponden al firmware activo; no deben extrapolarse a
los prototipos archivados.
