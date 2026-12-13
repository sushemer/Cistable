# Prototipo de monitoreo LTR con ESP32-S3 y BNO085

Este proyecto exploratorio usa ESP-IDF 5.x y C++ para leer tres IMU GY-BNO085
por SPI, calcular el índice de riesgo de volcadura LTR y permitir calibrar la
orientación mediante tare. Es un prototipo independiente; no corresponde al
firmware de producción de `firmware/MasterEsp/` y `firmware/SlaveEsp/`.

## Funciones del prototipo

- Lectura de orientación con *Game Rotation Vector* y aceleración lineal.
- Cálculo del LTR y emisión periódica de datos CSV por consola.
- Calibración del cero de los sensores al enviar `t` por UART.

## Dependencia y configuración

El proyecto utiliza el controlador `esp32_BNO08x`. Si se integra como
submódulo en un proyecto ESP-IDF:

```bash
git submodule add https://github.com/myles-parfeniuk/esp32_BNO08x.git components/esp32_BNO08x
git submodule update --init --recursive
```

Para clonar un repositorio que ya contiene el submódulo:

```bash
git clone --recursive <URL_DEL_REPOSITORIO>
```

Los directorios generados pueden excluirse del control de versiones con:

```gitignore
build/
managed_components/
sdkconfig
```

Un componente ESP-IDF escrito en C++ debe registrar su archivo `.cpp`. Ejemplo
de `main/CMakeLists.txt`:

```cmake
idf_component_register(SRCS "main.cpp"
                       INCLUDE_DIRS ".")
```

La función de entrada C++ puede exportarse con enlace C:

```cpp
extern "C" void app_main(void) {
    // Punto de entrada del prototipo.
}
```

## Conexión SPI de referencia

Los tres sensores comparten reloj, MOSI y MISO; cada uno tiene CS, HINT y RST
independientes. Confirma la revisión de placa y el cableado antes de conectar.

| Señal | ESP32-S3 | IMU 1 (cabina) | IMU 2 (tanque izquierdo) | IMU 3 (tanque derecho) |
|---|---:|---:|---:|---:|
| SCK | GPIO 12 | SCL | SCL | SCL |
| MOSI | GPIO 11 | SDA / DI | SDA / DI | SDA / DI |
| MISO | GPIO 13 | SDO / DO | SDO / DO | SDO / DO |
| CS | Individual | GPIO 10 | GPIO 14 | GPIO 17 |
| HINT / INT | Individual | GPIO 9 | GPIO 21 | GPIO 18 |
| RST | Individual | GPIO 3 | GPIO 4 | GPIO 5 |
| Alimentación | 3,3 V / GND | 3,3 V / GND | 3,3 V / GND | 3,3 V / GND |

## Cálculo del LTR

El LTR expresa el desequilibrio de carga entre las ruedas izquierda y
derecha. La fórmula documentada para este prototipo es:

`LTR = (2 * h * ay_efectiva) / (T * g)`

Donde `h` es la altura del centro de gravedad (1,8 m), `T` el ancho de vía
(2,2 m), `g` la aceleración de gravedad (9,81 m/s²) y `ay_efectiva` la
aceleración lateral ajustada por el roll:

`ay_efectiva = ay_promedio * cos(roll) + g * sin(roll)`

Como referencia exploratoria, el documento considera `|LTR| = 0,6` una alerta
y `|LTR| = 1,0` un riesgo de volcadura inminente. Estos valores no sustituyen
la calibración ni los umbrales del firmware de producción.

## Compilar y ejecutar

Desde el directorio raíz del proyecto ESP-IDF:

```bash
idf.py build
idf.py -p <PUERTO> flash monitor
```

La salida CSV de referencia contiene:

```text
Roll_Cabina, Roll_Tanque_Izq, Roll_Tanque_Der, Ay_Promedio, LTR_Calculado
0.12, 0.15, 0.10, 0.02, 0.003
```

Para el tare, coloca el prototipo en una superficie nivelada y envía el
carácter `t` por el monitor serie. La orden redefine la orientación actual de
las tres IMU como cero; valida cada lectura antes de usar los resultados.
