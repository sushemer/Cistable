# SlaveEsp: nodo trasero ESP32-S3

Firmware ESP-IDF 5.5.2 para ESP32-S3 (`esp32s3`). Lee BNO08x por SPI2 y envía
muestras al Master por ESP-NOW. El registro en microSD por SPI3 es opcional y está deshabilitado
por defecto. El flujo actual usa el [monitor serial](../../tools/analisis_serial/)
del frontal o de un nodo que imprima el mismo diagnóstico.
El mapa siguiente es el pinout de referencia ESP32-S3. Los GPIO se aplican
mediante las opciones de menuconfig; confirma que coincidan con el módulo y el
cableado antes de activar la opción de pinout confirmado.

## Pines y agua

En **Cistable: hardware y comunicación → 1. Pines y cableado**, configura los
GPIO del Slave según este pinout de referencia, distinto del Master:

| Componente / señal | Configuración ESP32-S3 |
|---|---|
| BNO08x, SPI2 a 3 MHz | MOSI 3, MISO 16, SCK 15, CS 10, HINT 11, RST 12 |
| microSD, SPI3 a 4000 kHz | MISO 41, MOSI 47, SCLK 40, CS 21 |
| RS-485, UART2 a 9600 8N1 | TX 17, RX 18 |
| Modbus RTU del sensor de agua | Dirección 1, registro `0x0004` |
| Relé del sensor de agua | GPIO 4, activo en alto |

MasterEsp y SlaveEsp tienen como objetivo ESP32-S3. Las asignaciones antiguas
de ESP32 clásico no corresponden a este pinout. Los GPIO y parámetros de
periféricos se pueden ajustar en menuconfig. `CISTABLE_PINOUT_CONFIRMED` debe
habilitarse solo después de comprobar el cableado; de lo contrario el firmware
no inicia los periféricos.

La MAC STA real del Master se configura en **3. Radio y red auxiliar**.
Los antiguos `slave_pins.h` no se incluyen. La MAC propia se imprime antes
de verificar el cableado. Con GPIO/MAC inválidos no se inician periféricos.

| Componente | Opciones del menú | Bus predeterminado |
|---|---|---|
| IMU | IMU MOSI/MISO/SCLK/CS/HINT/RST | SPI2, 3 MHz |
| MicroSD | microSD MOSI/MISO/SCLK/CS | SPI3, 4 MHz |
| Agua real | Agua RS485 TX/RX, relé opcional | UART2, 9600 8N1 |
| Radio | MAC STA del nodo remoto | MAC STA del Master; canal 1 |

PS0 y PS1 del BNO08x deben seleccionar SPI. **4. Agua y relé** usa por defecto
100% fijo supuesto, marcado simulado, sin sensor ni relé. Permite seleccionar
sin nivel, lectura fija ajustable de banco o sensor Modbus real.
El modo real conserva dirección Modbus 1, registro `0x0004`, relé activo alto
y ciclo de 5 s encendido / 60 s apagado. Los umbrales y configuración del tanque
conservan su ruta existente. Polaridad, uso del relé, encendido/apagado,
estabilización, UART y Modbus ahora se ajustan en ese menú; apagado 0 mantiene
alimentación continua. El modo de banco publica continuamente, sin ciclos de relé.
SPI, periodos y vigencia de IMU están en **2. IMU, periodos y pantalla**;
registro, reloj y cola SD en **5. Registro microSD**. Con SD apagada no se exigen
sus pines. Al reactivarla, configura y verifica también los GPIO de microSD
indicados en la tabla.

## Registro opcional en microSD

Solo se utiliza al activar **5. Registro microSD → Registrar en microSD**.

Cada montaje crea una carpeta nueva `S000001`, `S000002`, etc., con un único
CSV. Empieza como `REGISTRO.CSV`; con la primera fecha GPS válida se renombra
a `LTR_CAL_YYYYMMDD_HHMMSS.csv`, en hora de Tijuana, conservando las filas previas.
Si nunca hay fecha válida, conserva el nombre provisional. La columna `tipo`
identifica sesión, IMU frontal, IMU trasera,
GPS, agua, resultados, radio, sistema, eventos y calibración. Conserva tiempos relativos, calidad,
valores ausentes `nan` y UTC/hora de Tijuana del RMC cuando existe fecha válida.
La falta de GPS no elimina filas.

El frontal/GPS/resultados son snapshots de 10 Hz. La IMU trasera se registra con
cada lectura nueva recogida por su tarea y un diagnóstico periódico. No se
promete capturar cada reporte interno del sensor. El callback de radio y los
productores solo encolan con espera cero; una tarea de prioridad 1 escribe,
sincroniza cada segundo y reintenta la SD cada 5 s tras error por defecto. La cola
tiene 128 elementos, ajustables en menuconfig; sus descartes se cuentan por componente. No se formatea la SD
automáticamente ni se sobrescriben sesiones anteriores.

El [script de análisis](../../tools/analisis_microsd/) reúne los archivos
de la tarjeta en un libro Excel.

## Radio y tareas

- Slave → Master: `RearSensorPayload` v1 de 65 bytes cada 20 ms; incluye
  el cuerpo de 17 bytes, aceleración XYZ, relojes de lectura/envío, boot y
  secuencia. El Master no cuenta paquetes repetidos como muestras nuevas.
- Master → Slave: `DiagnosticPayload` v1 de 250 bytes cada 100 ms. Acepta también
  46 bytes antiguos (`legacy=1`), sin detalle individual de frontal/GPS.
  Actualizar ambos firmwares para el formato nuevo.
- Master → Slave: `CalibrationPayload` de 76 bytes, aproximadamente 1 Hz;
  registra épocas, motivos, duración, muestras y ceros en las filas `CALIBRACION` del CSV de sesión.
- `sensor_task`: consulta cada 5 ms y valida orientación/aceleración con edad
  menor de 500 ms por defecto; pausa, reportes y vigencia son configurables.
  Los getters del driver no se llaman dentro de sección crítica.
- `rs485_task`: en modo 3 publica tanque lleno cada segundo sin activar UART o
  relé. En los modos 1/2 registra intentos, errores
  y cambios de relé, conservando la última lectura válida con su tiempo.
- `esp_now_task`: un envío pendiente; cuenta fallos y omisiones.
- `sd_recorder`: único propietario de archivos, prioridad 1.
- El cliente auxiliar Wi-Fi/UDP sigue activo. Su servidor no está en este repo
  y no sustituye ESP-NOW.

## Compilación y diagnóstico

En esta carpeta, con entorno ESP-IDF, fija el objetivo de compilación a
ESP32-S3 antes de configurar y compilar:

```powershell
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
# Con pinout/MAC y memoria de placa confirmados:
idf.py -p COMx flash monitor
```

La partición de aplicación tiene 3 MiB. El archivo `sdkconfig.defaults`
selecciona `esp32s3`. Si el `sdkconfig` generado localmente conserva otro
objetivo, vuelve a seleccionarlo con `idf.py set-target esp32s3` y revisa las
opciones de menuconfig antes de compilar; los defaults no sustituyen
automáticamente todos los valores guardados.

| Síntoma | Revisar |
|---|---|
| Pinout/MAC inválido | menuconfig: GPIO confirmados, disponibles y distintos; MAC STA del Master |
| Sin carpeta SD | Alimentación/SPI3/FAT y errores serie; no necesita GPS |
| Sin frontal/GPS en CSV | Enlace y firmware de retorno de 250 bytes |
| `dropped_*` aumenta | SD lenta/ausente/llena, pico de cola; las filas descartadas no se recuperan |
| `write_errors` aumenta | Tarjeta o sincronización; se abrirá otra sesión al recuperarse |
| Agua `nan`, error 7 | Modo de prueba sin agua |
| IMU inválida | PS0/PS1, SPI2, HINT/RESET, alimentación y tiempos de lectura |

Falta validar el conjunto en placas reales. Compilar y probar CSV en PC no
confirma tiempos de SD, calidad del radio ni el modelo físico en marcha.
