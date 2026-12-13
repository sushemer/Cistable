# Prueba analógica de nivel 4–20 mA

Este proyecto ESP-IDF lee una señal analógica de un sensor de nivel tipo lazo
de corriente. Convierte la tensión de una resistencia de medida a corriente y
escala linealmente **4–20 mA** a un rango configurado de **0–3 m**. Muestra
lectura ADC, tensión, corriente y nivel aproximado cada segundo.

## Hardware y pines

- Placa ESP32-S3.
- Entrada analógica **ADC1_CH6, GPIO7**.
- Resistencia de medida configurada en el código a **150 Ω**; a 20 mA produce
  aproximadamente 3 V.
- Sensor de corriente y fuente de alimentación conforme a la hoja de datos.
- GND de referencia común entre la resistencia de medida y el ESP32-S3.

No conectes una salida de 12/24 V directamente al GPIO. Verifica el esquema del
lazo y la potencia de la resistencia antes de alimentar el sensor; la entrada
ADC no debe exceder el límite de la placa. Los parámetros editables están al
inicio de [`main/main.c`](main/main.c).

## Compilar y cargar

Desde una terminal con ESP-IDF activo:

```powershell
Set-Location .\sensores\agua\ADC-agua
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

El programa usa ADC oneshot y calibración del ADC cuando está disponible. Si
la calibración no existe en la placa, imprime una conversión lineal de
respaldo; calibra el sistema con instrumentos antes de tomar el nivel como una
medida física.
