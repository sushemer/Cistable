# Pantalla e interfaz de riesgo de MasterEsp

El módulo de producción presenta en una pantalla **ST7796S de 320 × 480 nativos**, usada en **480 × 320 horizontal**,
la interfaz de riesgo de volcadura construida con **LVGL**. El puerto LCD y
la interfaz están implementados en `display_port.c` e `interface.c`; el
puente que recibe GPS y telemetría está en `display_module.c`.

## Bus y pines

La pantalla usa `SPI2_HOST`, inicializado por el bus compartido de MasterEsp:

Los GPIO se precargan en **menuconfig → Cistable: hardware y comunicación →
1. Pines y cableado**: LCD SCLK 12, MOSI 11, MISO 13, CS 10, DC 9 y RESET 8.
MISO y RESET pueden ser `-1` si no se usan. El botón opcional conserva GPIO 1
(pull-up, activo bajo) y no se inicializa ni consulta hasta habilitarlo en ese menú.
El táctil sigue desactivado: su configuración
no forma parte del pinout confirmado y debe revisarse antes de habilitarlo.

## Interfaz y ejecución

### Voltear la pantalla horizontal desde menuconfig

En el proyecto **MasterEsp**, abrir `idf.py menuconfig` y entrar en:

**Cisterna LTR → 5. Pantalla → Voltear pantalla horizontal 180°**.

- Desactivado, predeterminado: orientación horizontal actual, 90° respecto al panel nativo.
- Activado: horizontal invertida, 270° respecto al panel nativo.

Las dos opciones conservan **480 × 320**. Guardar, ejecutar `idf.py build` y cargar
el firmware del Master para aplicar el cambio. No es un menú táctil ni un giro
automático durante el uso. La orientación de las IMU y el cálculo LTR conservan
su configuración.

### Colores desde menuconfig

En **MasterEsp → Cisterna LTR → 5. Pantalla → Colores (RGB hexadecimal)** se
ajustan el panel y el texto de cada estado, además del fondo exterior al panel.
La velocidad, los avisos y los iconos usan el color del texto del estado.

Se escribe `0xRRGGBB`, sin `#`: dos dígitos de rojo, dos de verde y dos de azul.
Los predeterminados conservan la vista actual:

| Uso | Panel | Texto e iconos |
|---|---|---|
| SEGURO | `0x00A63E`, verde | `0xFFFFFF`, blanco |
| PRECAUCIÓN | `0xFFB000`, amarillo | `0x000000`, negro |
| PELIGRO | `0xD50000`, rojo | `0xFFFFFF`, blanco |
| VIGILANDO, calibración y avisos sin evaluación completa | `0x454B50`, gris | `0xFFFFFF`, blanco |
| Fondo exterior | `0x000000`, negro | — |

Por ejemplo, rojo puro es `0xFF0000`, verde puro `0x00FF00` y azul puro
`0x0000FF`. Elegir un texto que contraste con el panel. Guardar, compilar y
cargar el Master para aplicar los cambios. El color no modifica los umbrales,
el cálculo LTR ni los mensajes de cada estado. Estas opciones no se cambian
desde la LCD ni requieren modificar el Slave.

### Vista de conducción

La vista horizontal de 480 × 320 usa un panel de colores ampliado. Dentro del
panel aparece solo el camión del perfil seleccionado, abajo a la izquierda;
la velocidad queda abajo a la derecha. Al arrancar se muestra el último modelo
seleccionado con BOOT, restaurado desde NVS. Si no hay uno válido y utilizable, se usa **Cisterna LTR →
1. Datos del vehículo y tanque → Modelo inicial si no hay selección guardada**.
Sus medidas se ajustan por separado en los
submenús del pequeño y del grande; el grande trae supuestos provisionales para pruebas.
BOOT del S3 (GPIO 0) alterna el perfil completo con una pulsación sostenida de
1,2 s. La imagen se actualiza desde el perfil realmente aplicado en la telemetría.
El color y el estado son lo principal: estado en fuente de 36 px,
velocidad secundaria de 20 px en la esquina inferior derecha y símbolos
discretos únicamente cuando faltan datos o no son utilizables.
La [guía de símbolos](README_SIMBOLOS.md) incluye las imágenes de GPS, enlace,
IMU frontal y trasera, el aviso general y el significado de cada uno.
Durante el tare indica `CALIBRANDO` y pide mantener detenido o señala la IMU
que falta. Sin velocidad válida muestra `-- km/h`; con GPS válido muestra
la velocidad redondeada, sin cambiar la precisión utilizada en el cálculo.

| Color y estado | Significado |
|---|---|
| Verde, `SEGURO` | Evaluación completa y riesgo bajo |
| Amarillo, `PRECAUCIÓN` | Advertencia detectada |
| Rojo, `PELIGRO` | Umbral de riesgo alto alcanzado |
| Gris, `VIGILANDO`, símbolo y `-- km/h` | Lectura parcial; no aparece una pantalla grande de GPS |
| Gris, `IMU SIN LECTURA` / `DELANTERA` o `TRASERA` | Falta la lectura vigente de esa IMU, no del GPS |
| Gris, `SIN ENLACE` / `NODO TRASERO` | No hay recepción utilizable del Slave; no se atribuye una avería a su IMU |
| Gris, `SIN SENSORES` / `IMU DELANTERA Y TRASERA` | Ninguna IMU aporta una lectura válida |
| Gris, `CALIBRANDO` / `MANTENER DETENIDO` | Se está reuniendo la referencia inicial |
| Gris, `DETÉNGASE` / `PARA CALIBRAR` | Se detecta movimiento y la referencia sigue pendiente |

Si ya existe evidencia de precaución o peligro, mantiene amarillo/rojo como
estado principal; el GPS ausente se indica solo con símbolo y velocidad desconocida.
No hay avisos grandes o temporizados de GPS, configuración pendiente, modelo
degradado ni velocidad simulada. Verde requiere entradas y perfil válidos;
las medidas locales de menuconfig corresponden al modelo restaurado. Satélites, HDOP,
ventanas y 100% fijo de agua quedan en consola y registros. El agua continúa
como entrada operativa del cálculo, aunque no ocupa la vista principal.
La política de riesgo es compartida con el CSV. BOOT puede habilitarse o
deshabilitarse en **Cistable: hardware y comunicación → Pines y cableado**.
Usarlo con el vehículo detenido; el GPS válido que indique movimiento rechaza
el cambio. Sin GPS el operador debe verificar el reposo. La selección se guarda
en NVS y menuconfig define el modelo inicial de respaldo. No se añadió interacción táctil.
La GUI no calcula LTR: consume `display_telemetry_t` producido por MasterEsp.

Las fuentes propias añaden acentos españoles con respaldo Montserrat de LVGL.

El proyecto se compila con **ESP-IDF 5.5.2**. El puerto crea la tarea LVGL
con prioridad 2 y pila de 8192 bytes; el temporizador de tick de LVGL tiene
un periodo de 2 ms. Para cambiar resolución/controlador, actualiza `display_port.c`; para pines,
el archivo local y valida el bus SPI2 y la interfaz antes de instalar el
cableado.

## API del módulo

| Función | Parámetros y retorno | Uso |
|---|---|---|
| `display_module_start()` | Sin parámetros; `void`. | Inicializa el puerto LCD, LVGL y la interfaz. Lo llama la tarea de arranque del Master. |
| `display_module_update(gps, telemetry)` | Snapshot GPS opcional y `display_telemetry_t`; `void`. | Actualiza las vistas con el estado calculado y llama a la interfaz; no calcula LTR. |
| `display_init()` | Sin parámetros; devuelve `lv_display_t *` o `NULL` ante fallo. | Inicializa panel ST7796S, controlador SPI y tarea LVGL. |
| `display_lock()` / `display_unlock()` | Sin parámetros; `void`. | Adquiere/libera el mutex del puerto LVGL para actualizaciones fuera de la tarea de GUI. |
| `interface_init(display)` | Display LVGL; `void`. | Crea objetos de interfaz y configura su estado inicial. |
| `interface_poll_truck_button()` | Sin parámetros; `void`. | Consulta el botón habilitado en menuconfig y cambia el perfil al cumplir el tiempo de pulsación. |
| `interface_update(gps, telemetry)` | Snapshot GPS opcional y telemetría; `void`. | Refresca colores, textos, iconos, velocidad y vehículo según riesgo/calidad. |

Los colores de interfaz solo cambian la presentación. Los umbrales y datos de
telemetría se mantienen en el cálculo de `main.c`; no duplicar lógica de riesgo
en LVGL.
