# Componentes auxiliares de MasterEsp

`Apoyo/` contiene los adaptadores locales que conecta el componente principal
de [`MasterEsp/`](../). No es un proyecto ESP-IDF independiente.

| Ruta | Función |
|---|---|
| [`field_espnow/`](field_espnow/) | Inicializa la radio y proporciona recepción de tramas ESP-NOW al Master. |
| [`imu_bno085/`](imu_bno085/) | Adaptador C/C++ entre el firmware y el driver de la IMU. |
| [`components/esp32_BNO08x/`](components/esp32_BNO08x/) | Driver del sensor BNO08x usado por el adaptador. |

El proyecto también usa módulos de GPS, pantalla, LTR y modelo de líquido bajo
[`../main/modules/`](../main/modules/). Los formatos ESP-NOW se mantienen en
[`../main/tank_payload.h`](../main/tank_payload.h) y
[`../../shared/master_telemetry_payload.h`](../../shared/master_telemetry_payload.h).
El cliente Wi-Fi/UDP auxiliar reside en
[`../main/network_client.c`](../main/network_client.c); no sustituye el enlace
principal ESP-NOW.

La dependencia del driver BNO08x está incluida localmente en
`components/esp32_BNO08x/`. Antes de modificarla, consulta su licencia y su
documentación de origen en el propio componente. Las carpetas generadas de
compilación no deben editarse manualmente.
