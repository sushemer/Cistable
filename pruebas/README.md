# Pruebas y evidencias

Esta carpeta conserva experimentos de dispositivos, ensayos de comunicación,
firmware de validación y resultados. Los registros originales se mantienen
junto a la prueba que los produjo; no deben borrarse ni sobrescribirse al
actualizar documentación.

## Secciones

- [`01-Comunicacion/`](01-Comunicacion/README.md): BLE, Wi-Fi, ESP-NOW y
  registros de enlaces entre nodos.
- [`02-Dispositivos/`](02-Dispositivos/README.md): GPS, pantalla, microSD y
  prototipos de sensores.
- [`02-Dispositivos/prototipos-historicos/`](02-Dispositivos/prototipos-historicos/README.md):
  proyectos antiguos de sensores trasladados desde `sensores/`.
- [`03-Junto/`](03-Junto/02-IMUS/imu_cisterna_bomberos/README.md): registros
  colaborativos de IMU.
- [`Calibracion IMU/`](Calibracion%20IMU/esp32-master/README.md): firmware
  experimental de calibración.

Los proyectos de esta carpeta son de prueba, salvo que su documentación indique
explícitamente lo contrario. La línea de producción está en
[`../firmware/VF/`](../firmware/VF/).
