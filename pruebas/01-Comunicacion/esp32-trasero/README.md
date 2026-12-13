# Pruebas de comunicación del nodo de cisterna

Esta carpeta está reservada para resultados de ensayos de comunicación del
nodo trasero. No contiene un firmware de producción independiente; conserva
los registros de cada sesión con fecha, hardware, canal y versión cargada.

El firmware activo del nodo de cisterna está en
[`firmware/SlaveEsp/`](../../../firmware/SlaveEsp/). El enlace principal usa
ESP-NOW con un paquete de sensores de 17 bytes y una respuesta de telemetría
de 46 bytes. El código conserva también un reporte auxiliar Wi-Fi/UDP; su
servicio receptor no está incluido en el repositorio. Los formatos vigentes
se documentan en [`../../../docs/protocolos/`](../../../docs/protocolos/).
