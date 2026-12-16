# Monitor serial: captura de ensayos y Excel

Para las pruebas se registra todo por **monitor serial** con una laptop
conectada al Master (frontal). La microSD sigue disponible en el firmware,
pero está desactivada por defecto y no se usa en este flujo.

El proceso tiene dos pasos:

1. **Durante el ensayo:** `tools/capturar_monitor_serial.py` lee el puerto,
   muestra el monitor en pantalla y guarda el `.log` y los CSV.
2. **Al terminar:** `tools/analisis_serial/generar_excel.py` convierte esa
   carpeta en `analisis.xlsx`, con un resumen, gráficas y el recorrido GPS.

Solo se usan los datos del **Master y del Slave**: las líneas `@MASTER {...}`
que imprime el Master con su IMU frontal, GPS, LTR y calibración, y cada
paquete de la IMU trasera que recibe del Slave. Cualquier otro texto del
puerto queda guardado en `mensajes.csv` y no se mezcla con los datos.

## 0. Preparar la laptop (una sola vez)

Se necesita Python 3. El Python de ESP-IDF ya trae `pyserial`. Para generar
el Excel hace falta `openpyxl`. Desde la raíz del repositorio:

```powershell
python -m pip install -r .\tools\analisis_serial\requirements.txt
```

No hace falta tener Excel instalado para generar el archivo.

## 1. Configurar qué imprime el Master (menuconfig)

En `firmware/MasterEsp`:

```powershell
idf.py menuconfig
```

Entrar en **Cistable: hardware y comunicación → 6. Monitor serial del Master**:

| Opción | Para qué sirve | Recomendado |
|---|---|---|
| Imprimir datos completos del Master | Activa las líneas `@MASTER`. Si está en **No**, solo salen mensajes de servicio y error, y no hay datos para el Excel. | **Sí** |
| Periodo de impresión de diagnóstico y LTR (ms) | Cada cuánto se imprime el diagnóstico. 100 ms equivale a 10 líneas por segundo. | 100 |
| Imprimir diagnóstico: IMU frontal, GPS, agua, LTR y riesgo | Es la parte principal. Sin ella el Excel no tiene LTR, velocidad ni recorrido. | **Sí** |
| Imprimir cada paquete recibido de la IMU trasera (Slave) | Una línea por paquete del Slave. Es la salida más frecuente, así que se puede apagar si el puerto no alcanza. | Sí |
| Imprimir estado de calibración | Una línea por segundo con el avance de la calibración inicial. | Sí |

Guardar (`S`), salir (`Q`), compilar y cargar:

```powershell
idf.py build flash
```

Recomendaciones:

- **Velocidad del puerto.** Con todo activado el Master imprime unos 29 KB/s.
  Una consola a 115200 baudios solo transmite unos 11,5 KB/s, así que se
  perdería más de la mitad de las líneas. Por eso `sdkconfig.defaults` del
  Master deja la consola en **921600 baudios**, que es también el valor por
  defecto del script. Si ya existía un `sdkconfig`, hay que cambiarlo a mano en
  `menuconfig → Component config → ESP System Settings`: **Channel for console
  output = Custom UART** y **UART console baud rate = 921600**.
- La salida por el USB nativo del S3 es una copia de la consola UART. Mientras
  la UART siga a 115200, también va lenta. Por eso hay que subir los baudios
  aunque se use el USB nativo.
- Si por algún motivo se queda en 115200, imprimir el diagnóstico cada 200 ms
  y apagar la IMU trasera (unos 7,6 KB/s).
- Si al arrancar aparece `PINOUT PENDIENTE/INVALIDO`, primero hay que
  configurar el cableado en menuconfig. El Master se detiene antes de imprimir datos.
- En el **Slave** la microSD queda en **5. Registro microSD → Registrar en
  microSD = No** (valor por defecto). Si un `sdkconfig` viejo la tiene
  activada, desactivarla ahí y volver a cargar.
- **Nodo receptor (opcional):** si la laptop se conecta a otro nodo que recibe
  los datos, ese nodo debe reenviar las líneas `@MASTER {...}` sin cambios.
  Su propio texto se guarda en `mensajes.csv` y no afecta el análisis.

## 2. Capturar el ensayo

1. Cerrar `idf.py monitor` o cualquier programa que esté usando el puerto.
2. Ver qué puerto tiene la placa:

   ```powershell
   python .\tools\capturar_monitor_serial.py --listar
   ```

3. Iniciar la captura desde la raíz del repositorio, con el puerto real:

   ```powershell
   python .\tools\capturar_monitor_serial.py --puerto COM7
   ```

   Por defecto guarda en `capturas\ensayo_AAAAMMDD_HHMMSS\`. Para elegir el
   nombre se usa `--salida`:

   ```powershell
   python .\tools\capturar_monitor_serial.py --puerto COM7 --salida capturas\ensayo01_curva
   ```

4. Hacer el recorrido. El monitor se ve en pantalla igual que con
   `idf.py monitor`. Si hay demasiado texto, `--ocultar-datos` muestra solo
   los avisos y un conteo cada 5 segundos.
5. Al terminar, presionar **Ctrl+C**. El puerto se cierra y se imprime
   cuántas líneas de cada tipo se guardaron.

Si el cable se desconecta o la placa se reinicia (con el USB nativo, el puerto
desaparece un momento), el script avisa, espera y se reconecta solo sin
perder lo ya guardado. Cada línea se escribe al disco en cuanto llega.

No se sobrescriben capturas: cada ensayo debe ir en una carpeta nueva.
La carpeta `capturas/` está en `.gitignore` para no subir ensayos al repositorio.

### Qué queda en la carpeta del ensayo

| Archivo | Contenido |
|---|---|
| `monitor.log` | Copia exacta, byte a byte, de todo lo recibido. Es el respaldo original. |
| `diagnostico.csv` | Master: IMU frontal, GPS, velocidad utilizada, agua, LTR (estático, dinámico, previsto), riesgo y resultados intermedios. |
| `imu_trasera.csv` | Cada paquete del Slave que recibió el Master (inclinación, aceleración, secuencia, tiempos del Slave). |
| `calibracion.csv` | Avance de la calibración inicial de ambas IMU. |
| `monitor.csv` | Contadores `dropped`/`errors` del monitor del Master. |
| `mensajes.csv` | Todo lo demás: avisos `I/W/E`, reinicios y líneas `@MASTER` dañadas. |

Todos los CSV tienen `linea` (número de línea en `monitor.log`) y `hora_pc`
(hora de la laptop al recibirla). Usan coma como separador y punto decimal.
Si Excel en español los abre en una sola columna, usar el `analisis.xlsx` del
paso 3 o importar con **Datos → Desde texto/CSV**.

Si se capturó con otro programa, como `idf.py monitor` o PuTTY, ese `.log`
también se puede convertir:

```powershell
python .\tools\capturar_monitor_serial.py --desde-log .\captura.log --salida capturas\ensayo_viejo
```

## 3. Generar el Excel

Con la captura ya cerrada:

```powershell
python .\tools\analisis_serial\generar_excel.py capturas\ensayo01_curva
```

Se crea `capturas\ensayo01_curva\analisis.xlsx`. Si ya existe, usar
`--sobrescribir` o `--salida otro.xlsx`, y cerrar el archivo en Excel antes.

### Hojas del Excel

| Hoja | Contenido |
|---|---|
| **Resumen** | Duración, reinicios, % de GPS válido, distancia, velocidad máxima, LTR máximos (pantalla, estático, dinámico, previsto), umbral crítico, tiempo hasta tener la calibración, paquetes del Slave perdidos/repetidos y tiempo en cada estado de riesgo. |
| **Graficas** | Velocidad (utilizada y GPS), LTR, inclinación frontal/trasera, estado de riesgo en el tiempo y recorrido GPS. Son gráficas nativas de Excel y se pueden editar. |
| **Cambios_riesgo** | Cada momento en que cambió el estado (SEGURO, PRECAUCIÓN, PELIGRO, INCOMPLETO), con velocidad y LTR en ese instante. |
| **Diagnostico** | Todas las columnas de `diagnostico.csv`, con `tiempo_s`, el riesgo en texto y el estado del GPS. |
| **IMU_Trasera** | Paquetes del Slave, con `perdidos`, `repetido` y `reinicio_slave` calculados por secuencia. |
| **Calibracion**, **Recorrido**, **Monitor**, **Mensajes** | El detalle de cada parte. |

El Excel **no recalcula** el LTR ni el riesgo: muestra lo que calculó el firmware.

### Cómo leer los datos

- **Riesgo:** 0 = SEGURO, 1 = PRECAUCIÓN, 2 = PELIGRO, 3 = datos incompletos o calibrando.
- **GPS (`gps_validation_state`):** 0 sin datos, 1 sin fix, 2 degradado, 3 válido, 4 vencido.
- **Calibración:** 0 esperando, 1 reuniendo muestras, 2 referencia lista.
- **Celdas vacías:** el dato no estaba disponible, por ejemplo velocidad sin
  GPS o LTR antes de la calibración. No se reemplazan por cero. Un cero real sí se conserva.
- **`tiempo_s`:** segundos según el reloj del Master desde el inicio de la
  captura. Si el Master se reinicia, los tramos se juntan uno tras otro (la
  columna `arranque` indica el tramo) y no se cuenta el tiempo apagado.
- Los campos `_us` están en microsegundos. `sent_us`, `orientation_us` y
  `acceleration_us` de la IMU trasera son del reloj del **Slave** y no se
  comparan con los del Master.
- **Recorrido:** solo usa fixes con GPS válido, cada fix una vez. Se abre un tramo
  nuevo si pasan más de 3 s sin fix, si hay un salto imposible (más de 180 km/h)
  o si se reinicia el Master. Se ajusta con `--separacion-gps` y
  `--vel-max-recorrido`. La distancia no incluye los cortes.
- **Paquetes perdidos:** un salto de secuencia puede venir del enlace ESP-NOW o
  de que el puerto serial no alcanzó. Comparar con `dropped` en Resumen: si
  `dropped` sube, el problema es la impresión serial, no el radio.

## Problemas comunes

| Síntoma | Qué revisar |
|---|---|
| `Esperando COM7 ... Access denied` | El puerto está abierto en otro programa (`idf.py monitor`, Arduino, PuTTY). Cerrarlo. |
| Al terminar dice *no llegó ninguna línea @MASTER de diagnóstico* | Menuconfig: "Imprimir datos completos" o "Imprimir diagnóstico" en No, puerto equivocado o pines pendientes. |
| Muchas líneas dañadas o `dropped` alto | El puerto no alcanza: revisar que la consola esté a 921600, subir el periodo de diagnóstico o apagar la impresión de la IMU trasera. |
| Caracteres raros en pantalla | Los baudios del script (`--baudios`) no coinciden con los del firmware. |
| `Falta pyserial` / `Falta openpyxl` | `python -m pip install -r .\tools\analisis_serial\requirements.txt` |
| `No se pudo escribir ... ¿Está abierto en Excel?` | Cerrar `analisis.xlsx` y repetir. |

## Para quien modifique el firmware

El formato de cada línea está en `firmware/MasterEsp/main/serial_monitor.c`.
La lista de columnas de los CSV está en
[`formato_monitor.py`](formato_monitor.py). Si se agrega un campo al firmware,
hay que añadirlo también ahí para que aparezca en el CSV y en el Excel.
