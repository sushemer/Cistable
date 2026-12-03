# Arquitectura del sistema

La arquitectura de producción se organiza en dos nodos ESP32-S3 y servicios
locales. MasterEsp adquiere datos de cabina y recibe el paquete del nodo de
cisterna; SlaveEsp lee su IMU y el sensor de nivel; ApEsp ofrece servicios
locales de red/telemetría. La implementación vigente está documentada en
[`firmware/VF/`](../../firmware/VF/README.md).

```text
BNO085 frontal ─┐
GPS6MV2 ────────┼──> MasterEsp (cabina) <── ESP-NOW, canal 1 ── SlaveEsp (cisterna)
Pantalla ───────┘                                              ├─ BNO08x
                                                              └─ QDY30A por RS-485

MasterEsp / SlaveEsp ── Wi-Fi local / UDP ──> ApEsp
```

## Diagramas de antecedentes

Las imágenes se recuperaron de los materiales de talleres incluidos en el
respaldo de Drive. Son diagramas conceptuales de una etapa de diseño, no
diagramas eléctricos *as-built* ni una especificación de la versión de
firmware.

1. [Diagrama de contexto del sistema](diagrama_contexto_sistema.png)
2. [Secuencia de flujo del sistema embebido](diagrama_flujo_sistema_embebido.png)
3. [Máquina de estados del nodo Master de cabina](maquina_estados_master_cabina.png)

## Lectura frente al código actual

Los diagramas describen la intención general de computación local y separación
cabina/cisterna. Algunos detalles pertenecen a propuestas anteriores:

- El diagrama de contexto muestra dos IMU en tanque y dos pantallas; la versión
  actual de SlaveEsp documenta una IMU y MasterEsp una pantalla ST7796S.
- El diagrama de secuencia incluye filtros y fusión Kalman, registro NVS/
  microSD y variables que no deben suponerse implementadas solo por aparecer
  en el dibujo.
- La máquina de estados usa umbrales `0.50` y `0.75` y un timeout de 200 ms;
  esos valores no son la configuración vigente del firmware.
- La documentación preliminar ESP-NOW contiene un formato de 29 bytes. El
  formato vigente es `TankPayload` de **17 bytes**; véase
  [`docs/protocolos/`](../protocolos/README.md).
- El cableado de buses también evolucionó: MasterEsp actual usa `SPI2_HOST`
  para pantalla y `SPI3_HOST` para la BNO085; SlaveEsp usa `SPI2_HOST` para su
  BNO08x. Los pinouts de producción están en los README de ambos nodos.

## Responsabilidades vigentes

- **MasterEsp:** lectura GPS e IMU frontal, cálculo de telemetría e interfaz;
  recibe la IMU trasera y nivel de agua por ESP-NOW, canal 1.
- **SlaveEsp:** adquisición de IMU, control por relé del QDY30A y lectura
  RS-485/Modbus RTU; transmite un paquete de 17 bytes cada 20 ms según su
  configuración actual.
- **ApEsp:** punto de acceso y servicios locales HTTP/UDP. No es una
  dependencia de Internet o de la nube para las funciones locales de
  adquisición y cálculo.

Los pines, protocolos y estados actuales deben contrastarse con
[`hardware/README.md`](../../hardware/README.md) y
[`docs/protocolos/`](../protocolos/README.md). No uses las imágenes para
cablear la unidad sin revisar el mapa de pines vigente.
