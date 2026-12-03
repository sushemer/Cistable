# Lectura RS-485 del sensor de agua

Proyecto ESP-IDF de prueba para enviar una solicitud Modbus RTU al QDY30A:
función `0x03`, dirección `1`, registro `0x0004`, un registro, a 9600 baudios
y 8N1. El programa comprueba cabecera y CRC-16/Modbus, informa el valor crudo o
el timeout y repite la lectura aproximadamente cada segundo.

## Hardware y pines

- Placa ESP32-S3.
- UART2 TX GPIO17 hacia DI del transceptor y RX GPIO18 desde RO.
- GND común entre placa, transceptor y la referencia de alimentación del
  sensor.
- Transceptor RS-485 con control de dirección automático, ya que el código
  usa UART en modo normal y no asigna RTS a DE/RE.
- Alimenta el QDY30A de acuerdo con su hoja de datos; confirma el mapa y la
  escala del registro antes de convertir el entero a profundidad.

El documento de evidencia de esta prueba está en
[`Prueba sensor de agua..pdf`](Prueba%20sensor%20de%20agua..pdf).

## Compilar y cargar

```powershell
Set-Location .\sensores\agua\RS485-Agua
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El código fuente está en [`main/main.c`](main/main.c). Si se modifica el
transceptor o se usa uno sin dirección automática, adapta el circuito de
control antes de transmitir.
