# Componentes de apoyo de MasterEsp

Esta carpeta contiene los componentes requeridos por
[`../`](../README.md). Las rutas que consume ESP-IDF se declaran en
[`../CMakeLists.txt`](../CMakeLists.txt); no es necesario modificar CMake al
compilar desde la ubicación actual.

| Componente | Ruta | Función |
|---|---|---|
| Enlace ESP-NOW | [`field_espnow/`](field_espnow/) | Inicializa Wi-Fi/ESP-NOW y entrega las tramas recibidas al Master. |
| Adaptador BNO08x | [`imu_bno085/`](imu_bno085/) | Expone una interfaz C/C++ para configurar el sensor y obtener muestras. |
| Driver BNO08x | [`components/esp32_BNO08x/`](components/esp32_BNO08x/README.md) | Dependencia local del sensor utilizada por el adaptador. |

## Integridad del paquete

La estructura compartida `TankPayload` está en
[`../main/tank_payload.h`](../main/tank_payload.h), no en esta carpeta. Tiene
17 bytes: cuatro valores `float` y una bandera de estado. El emisor de
[`SlaveEsp`](../../SlaveEsp/README.md) debe conservar exactamente la misma
disposición.

## Compilación y dependencia

Desde [`MasterEsp/`](../), con ESP-IDF 5.5.2 configurado:

```powershell
idf.py set-target esp32s3
idf.py build
```

El `CMakeLists.txt` del proyecto busca primero el driver en
`Apoyo/components/esp32_BNO08x/` y, si no está, lo busca en el submódulo
`../../Apoyo/esp32_BNO08x/` relativo a la carpeta `MasterEsp`. Si faltan ambos,
inicializa los submódulos del repositorio desde su raíz y comprueba que exista
el `CMakeLists.txt` del driver.
