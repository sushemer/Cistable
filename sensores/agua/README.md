# Pruebas de sensores de nivel de agua

Esta carpeta contiene cuatro proyectos ESP-IDF autónomos. Sirven para evaluar
lecturas analógicas o Modbus del QDY30A; no comparten necesariamente el mismo
transceptor, registro, GPIO ni objetivo de ESP32.

| Proyecto | Qué comprueba | Placa/cableado principal |
|---|---|---|
| [`ADC-agua/README.md`](ADC-agua/README.md) | Conversión de una señal de corriente 4–20 mA a nivel aproximado. | ESP32-S3, ADC1_CH6/GPIO7 y resistencia de 150 Ω. |
| [`agua2/README.md`](agua2/README.md) | Lectura Modbus RTU del registro `0x0004`. | ESP32 clásico, UART2 TX17/RX18; requiere dirección automática del transceptor o ajuste de hardware. |
| [`Prueba Lectura 1/README.md`](Prueba%20Lectura%201/README.md) | Captura Modbus en semidúplex del registro `0x0000`. | ESP32-S3, UART2 TX17/RX16 y RTS18 para DE/RE. |
| [`RS485-Agua/README.md`](RS485-Agua/README.md) | Lectura Modbus RTU del registro `0x0004`, con comprobación CRC. | ESP32-S3, UART2 TX17/RX18; transceptor con control de dirección adecuado. |

Los registros `0x0000` y `0x0004` son diferentes: verifica cuál utiliza tu
modelo de sensor y no interpretes un valor crudo como centímetros sin confirmar
la escala del fabricante.

## Resultado histórico

Un registro anterior de la prueba con cisterna mostró lecturas estables
alrededor de 1109–1117 y también varios timeouts. En esa prueba se informó un
margen aproximado de 1 cm y que encender el sensor sumergido no impidió obtener
la primera lectura; son observaciones de aquella configuración, no una
especificación ni garantía de precisión.

Para compilar cada prueba, entra en la carpeta indicada en su README, activa el
entorno ESP-IDF, selecciona el objetivo de la placa y ejecuta `idf.py build`.
Como estos proyectos cambiaron de ubicación, limpia la caché de compilación
antigua con `idf.py fullclean` si CMake conserva rutas anteriores.
