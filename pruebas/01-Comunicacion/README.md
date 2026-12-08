# Pruebas de comunicación

Esta sección reúne ensayos independientes de BLE, Wi-Fi y ESP-NOW, además de
las carpetas de resultados por nodo. Los ejemplos sirven para verificar enlaces
y no sustituyen las aplicaciones activas de producción.

- [`ble/`](ble): ensayos de BLE.
- [`wifi/`](wifi): conexión y punto de acceso Wi-Fi.
- [`esp-now/`](esp-now): emisor y receptor ESP-NOW.
- [`master/`](master): resultados asociados al nodo de cabina.
- [`esp32-trasero/`](esp32-trasero): resultados del nodo de cisterna.
- [`Resultado/herramientas/`](Resultado/herramientas): utilidades de
  análisis.

El firmware activo está directamente en [`firmware/`](../../firmware). Conserva cada
registro original junto a la prueba, indica la versión de firmware y no
sobrescribas los datos de sesiones anteriores.
