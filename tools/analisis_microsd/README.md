# Análisis de microSD y captura serial del Master

La microSD guarda **un CSV por sesión**, dentro de una carpeta como `S000001`.
Empieza como `REGISTRO.CSV`. Al llegar la primera fecha GPS válida, conserva
todo lo escrito y cambia su nombre a `LTR_CAL_YYYYMMDD_HHMMSS.csv`, con hora
de Tijuana del primer dato GPS válido. Si no llega fecha válida, conserva
`REGISTRO.CSV`. La pérdida posterior de GPS no cambia el nombre. La columna `tipo` distingue los componentes y
`tiempo_us` conserva el tiempo relativo del nodo trasero. Los tiempos del
Master permanecen en sus propias columnas. Los valores ausentes no se sustituyen
por cero. En la computadora, el script organiza ese archivo en **un Excel con
trece hojas**, gráficas editables y el recorrido GPS.

## Uso

Copie el único CSV de `S000001` desde la SD. Puede indicar el archivo o la
carpeta que lo contiene. Ejecute PowerShell desde esta carpeta:

```powershell
.\Analizar-Registro.ps1 -Sesion 'H:\S000001' -Salida '.\salida-ensayo01'
```

La salida debe ser una carpeta nueva o vacía, fuera de la carpeta del CSV original.
Se generan `analisis.xlsx` y `_intermedios/datos.json`, con los datos preparados
para la conversión. El recorrido se consulta en la hoja `Graficas` del Excel.
El script no modifica los originales.
Si un corte deja la última fila sin terminar, se omite y aparece un aviso en el análisis.

Requiere Python, Node, `@oai/artifact-tool` y las utilidades de hojas de cálculo.
La configuración predeterminada busca las dependencias instaladas en esta
computadora. Los parámetros `-Dependencias` y `-HerramientasExcel` permiten
indicar otras ubicaciones. No requiere pandas ni modificar ESP-IDF.

## Qué contiene el análisis

- `Resumen`: duración, calidad GPS, máximos, contadores de riesgo/cola,
  finalización de referencia por IMU y agua fija supuesta.
- `Graficas`: velocidad utilizada, LTR estático/dinámico/predicho, inclinaciones
  y recorrido GPS con longitud horizontal y latitud vertical. Las líneas unen
  posiciones válidas del mismo tramo; los cortes de señal quedan separados.
- `Calibracion`: época, estados, motivos, muestras, duración y ceros por IMU.
- `IMU_Frontal`, `IMU_Trasera`, `GPS`, `Agua`, `Resultados`, `Radio`, `Sistema`,
  `Eventos`, `Sesion`: columnas originales y tiempo trasero en segundos.
- `Recorrido`: fixes válidos distintos, coordenadas, UTC, velocidad, distancias
  dentro de cada tramo y referencia a la fila de la hoja `GPS`.

Los nombres de columnas originales se conservan. Los timestamps con sufijo `_us` están en
microsegundos; la columna añadida usa segundos. Los relojes Master y Slave
son distintos. Las gráficas usan el tiempo de recepción del nodo trasero.
Las filas de GPS son snapshots de 10 Hz, no fixes nuevos de 10 Hz. El porcentaje
válido se calcula sobre snapshots; el recorrido deduplica los fixes RMC.

Las celdas de métricas se calculan con fórmulas enlazadas a las hojas originales.
Las ausencias `nan` quedan vacías y no se convierten en cero. Las gráficas no
rellenan las pérdidas de velocidad. Los contadores de riesgo son cantidades
de snapshots, no segundos ni cantidades de accidentes.

## Recorrido y límites

La gráfica del recorrido usa longitud y latitud en los ejes. Se puede abrir
en Excel sin conexión a Internet.

Se exige GPS válido, flags RMC de estado/datos, coordenadas dentro de rango y
timestamp RMC positivo. Cada RMC se usa una vez. Se separan los tramos al perder
validez, cambiar de arranque, invertir el tiempo, dejar más de tres segundos
entre fixes o producir un salto equivalente a más de 180 km/h. Estos límites
son filtros del informe y se pueden ajustar con `preparar_sesion.py`; no son
criterios de peligro del vehículo. La distancia es la suma observada dentro
de tramos: no completa zonas sin GPS y puede diferir del recorrido real.

Sin posiciones suficientes se indica «Sin datos» en la distancia. No se dibuja
una ruta de ceros. Si faltan archivos o una fila está incompleta se muestra un
aviso. No se garantiza recuperar una SD dañada ni una pérdida de alimentación.

El conjunto de fixes/tramos del informe se decide al importar. Si modifica los
CSV o sus estados de calidad, vuelva a generar el análisis; editar una celda
en Excel no vuelve a ejecutar el filtro que selecciona los fixes y separa los tramos.

## Capturar el monitor serial del Master

En MasterEsp, abrir `idf.py menuconfig` → **Cistable: hardware y comunicación →
6. Monitor serial del Master**. **Imprimir datos completos del Master** permite
Sí/No; está activado por defecto. Guardar, compilar y cargar para aplicarlo.
El periodo de diagnóstico/LTR es configurable; la recepción trasera se imprime
por paquete y la calibración una vez por segundo. Desactivado conserva los
mensajes de servicio y error. No cambia el cálculo ni el enlace con el Slave.

Desde la raíz del repositorio, cerrar primero `idf.py monitor` para liberar el COM:

```powershell
python .\tools\capturar_monitor_master.py --puerto COM7 --salida H:\captura-master.log
```

El script actúa como monitor: muestra y guarda todo lo recibido, incluidos
avisos normales y las líneas `@MASTER` con IMU frontal/trasera, GPS, velocidad,
LTR, agua, resultados, estados de validez y referencias. `null` indica un valor
no disponible/no finito. Los ángulos están en grados, aceleración en m/s²,
giro en rad/s y velocidad en km/h. Las marcas `_us` son microsegundos y los
relojes de Master/Slave son independientes. No se imprimen todos los reportes
internos del BNO08x ni cada byte NMEA.

Terminar con **Ctrl+C** cierra el puerto y guarda lo recibido. Para desactivar
la impresión del firmware usar la opción No de menuconfig y volver a cargarlo;
Ctrl+C solo termina la captura de la laptop.

Requiere `pyserial`, incluido en Python de ESP-IDF. En otro Python:

```powershell
python -m pip install pyserial
```

Usar preferentemente USB nativo S3. Si usa consola UART, `--baudios` debe
coincidir con esa consola; 115200 puede ser insuficiente para la impresión
completa. No cambiar la UART del GPS. Las líneas de tipo `monitor` muestran
`dropped` y `errors`: una consola lenta puede causar descartes de cola.
El script conserva bytes y no sobrescribe un archivo existente. Esta captura
es independiente del conversor del CSV de microSD; no genera un informe
ni modifica los datos recibidos.
