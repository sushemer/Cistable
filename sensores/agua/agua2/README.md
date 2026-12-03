# Prueba Modbus del QDY30A: registro 0x0004

Proyecto ESP-IDF para consultar un registro de nivel del QDY30A y mostrar en el
monitor serie el valor crudo de 16 bits o el error de comunicación. Envía una
solicitud Modbus RTU de función `0x03`, dirección `1`, registro `0x0004`, un
registro, a 9600 baudios y 8N1 aproximadamente cada segundo.

## Hardware y pines

El artefacto de compilación conservado para este proyecto corresponde a ESP32
clásico; vuelve a seleccionar el objetivo si se usa otra placa.

| UART2 del ESP32 | Transceptor RS-485 |
|---|---|
| TX GPIO17 | DI |
| RX GPIO18 | RO |
| GND | GND común |

El código opera UART en modo normal y no asigna RTS para controlar DE/RE.
Utiliza un transceptor con dirección automática o adapta el control de
transmisión de forma segura antes de conectar un módulo RS-485 convencional.
Alimenta el QDY30A según su hoja de datos; no tomes el número crudo como
centímetros sin confirmar su escala.

## Compilar

```powershell
Set-Location .\sensores\agua\agua2
idf.py set-target esp32
idf.py build
idf.py -p COMx flash monitor
```

Si la placa conectada no es ESP32 clásica, usa el objetivo correspondiente y
revisa que los GPIO y el periférico UART seleccionados estén disponibles.
