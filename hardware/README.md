# Hardware

Esta sección reúne las señales por definir para el montaje y los datos físicos y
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
| Capacidad indicada de la cisterna | 1.200–1.500; unidad y capacidad útil por confirmar |
| Diámetro de la cisterna | 220 cm |
| Altura de la cisterna | 124 cm |
| Largo de la cisterna | 304 cm |
| Distancia entre ejes del camión | 392 cm |

Estas medidas son referencias pendientes de comprobar en la unidad. No se ha
confirmado si la capacidad indicada está en litros o galones. Las dimensiones
usadas por el modelo geométrico producen aproximadamente 6513 L para una elipse
completa; eso no confirma la capacidad útil real del tanque.

## Criterios de alimentación y cableado

La alimentación disponible es de **12 V CC**. La propuesta de diseño usa
convertidores buck; el regulador previsto es **XL4015 con salida de 5 V**.
La obtención y distribución de 3,3 V dependen de las placas y módulos elegidos.
Confirma la corriente de salida, margen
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

## Pines predeterminados y objetivos de compilación

El cableado nuevo se configura en **menuconfig → Cistable: hardware y comunicación →
1. Pines y cableado**, dentro de cada proyecto. Los antiguos `.h` locales ya no
se incluyen; véanse los README de [Master](../firmware/MasterEsp/)
y [Slave](../firmware/SlaveEsp/).
MasterEsp y SlaveEsp tienen objetivo ESP32-S3 (`esp32s3`). SlaveEsp usa dos
buses SPI independientes: SPI2 para BNO08x y SPI3 para microSD. Sus asignaciones
se pueden editar en menuconfig; el firmware no inicia los periféricos hasta
confirmar un pinout válido. Verifica los GPIO contra la placa instalada antes
de habilitar esa confirmación.

| Nodo | Componente | Bus | Señales configurables |
|---|---|---|---|
| Frontal | LCD ST7796S | SPI2 | MOSI, SCLK, CS, DC; MISO/RESET opcionales |
| Frontal | BNO085 | SPI3 | MOSI, MISO, SCLK, CS, HINT, RESET |
| Frontal | GPS | UART2, 9600 8N1 por defecto | RX del S3; TX opcional |
| Frontal | Botón | Entrada con pull-up | Opcional |
| Trasero | BNO08x | SPI2, 3 MHz | MOSI 3, MISO 16, SCK 15, CS 10, HINT 11, RST 12 |
| Trasero | MicroSD | SPI3, 4000 kHz | MISO 41, MOSI 47, SCLK 40, CS 21 |
| Trasero | Agua real | UART2/RS-485, 9600 8N1 | TX 17, RX 18; Modbus dirección 1, registro `0x0004` |
| Trasero | Relé del sensor de agua | GPIO | GPIO 4, activo en alto |

El perfil de memoria depende del objetivo y la placa configurados; no asumir
que ambos nodos comparten el mismo módulo. Los GPIO de flash/PSRAM interna no
están disponibles para periféricos. La
microSD y la pantalla usan señales SPI del mismo tipo, pero no comparten un
cableado físico: están en placas distintas y cada una requiere sus señales
propias. Consultar [MasterEsp](../firmware/MasterEsp/),
[SlaveEsp](../firmware/SlaveEsp/).

## Diagramas y antecedentes

- [`conexiones/`](conexiones): diagramas de una propuesta anterior; muestran
  componentes y conexiones diferentes al firmware actual.
- [`diagramas/`](diagramas): índice para esquemas físicos.
- [`docs/arquitectura/`](../docs/arquitectura): diagramas de
  antecedentes, marcados con sus diferencias respecto de la implementación.
- [`docs/decisiones/`](../docs/decisiones): justificación y estado
  de los criterios de hardware.

Los diagramas históricos no definen el cableado nuevo; contrastarlos con
menuconfig y los módulos reales cuando se complete el montaje.
