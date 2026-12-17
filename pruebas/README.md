# Pruebas y evidencias

Esta carpeta conserva experimentos de dispositivos, ensayos de comunicación,
firmware de validación y resultados. Los registros originales se mantienen
junto a la prueba que los produjo; no deben borrarse ni sobrescribirse al
actualizar documentación.

## Secciones

- [`01-Comunicacion/`](01-Comunicacion): BLE, Wi-Fi, ESP-NOW y
  registros de enlaces entre nodos.
- [`02-Dispositivos/`](02-Dispositivos): GPS, pantalla y microSD.
- [`../sensores/`](../sensores): proyectos activos de prueba
  individual de agua, GPS e IMU.
- [`03-Junto/`](03-Junto/02-IMUS/imu_cisterna_bomberos): registros
  colaborativos de IMU.
- [`Calibracion IMU/`](Calibracion%20IMU/esp32-master): firmware
  experimental de calibración.
- [`Implementacion de Cistable/README.md`](Implementacion%20de%20Cistable/README.md):
  tres pruebas de calibración del modelo matemático, con resumen de estados
  verde, amarillo y rojo.

Los proyectos de esta carpeta son de prueba, salvo que su documentación indique
explícitamente lo contrario. La línea de producción está en [`../firmware/`](../firmware).
