# Arquitectura del sistema

El sistema tiene dos nodos: **MasterEsp**, en cabina, compilado para ESP32-S3,
y **SlaveEsp**, en la parte trasera, cuyo `sdkconfig` actual selecciona el
objetivo ESP32 clásico (`esp32`). El Master recibe su IMU frontal, el GPS y las muestras
traseras; calcula el LTR y actualiza la pantalla. El Slave adquiere su IMU y
registra los componentes y resultados en microSD.

El agua se toma al 100% por defecto, sin activar sensor ni relé. El modo de
medición real queda disponible en la configuración. Los nodos se comunican por
ESP-NOW, canal 1 por defecto, configurable en ambos.

## Recorrido de los datos

```mermaid
flowchart LR
    IF[IMU frontal] --> M[MasterEsp: cálculo LTR]
    GPS[GPS] --> M
    IT[IMU trasera] --> S[SlaveEsp]
    S -->|ESP-NOW: muestras traseras| M
    M --> LCD[Pantalla LCD]
    M -->|ESP-NOW: resultados y calibración| S
    S --> SD[MicroSD: CSV por sesión]
    SD -->|Copiar a la computadora| C[Conversor]
    C --> X[Excel: tablas, gráficas y recorrido GPS]
```

1. Cada nodo recoge sus lecturas con sus tiempos de adquisición.
2. El Slave envía sus muestras al Master; este comprueba validez, vigencia y referencia.
3. El Master calcula el riesgo con los datos disponibles y actualiza la LCD.
   Sin GPS válido, la velocidad es desconocida; no se sustituye por cero.
4. El Master devuelve diagnóstico, resultados y calibración al Slave, que los
   registra junto con su IMU y el dato de agua, sin esperar fecha GPS.
5. Al terminar la prueba se copian los CSV de la tarjeta a la computadora y
   se convierten a un libro Excel para análisis.

El cliente Wi-Fi/UDP auxiliar es opcional y se conserva como función existente.
Su receptor externo no forma parte del repositorio. La configuración de GPIO,
periodos y comunicaciones está en menuconfig de
[Master](../../firmware/MasterEsp/) y [Slave](../../firmware/SlaveEsp/).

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
  formato vigente es `RearSensorPayload` de **65 bytes** con cuerpo
  `TankPayload` de 17 bytes; véase
  [`docs/protocolos/`](../protocolos).
- El cableado de buses también evolucionó: MasterEsp actual usa `SPI2_HOST`
  para pantalla y `SPI3_HOST` para la BNO085; SlaveEsp usa `SPI2_HOST` para su
  BNO08x y `SPI3_HOST` para microSD. SlaveEsp se compila actualmente para
  ESP32 clásico; los GPIO predeterminados están en menuconfig y requieren
  confirmar el cableado real antes de iniciar periféricos.

## Responsabilidades vigentes

- **MasterEsp:** lectura GPS e IMU frontal, cálculo de telemetría e interfaz;
  recibe la IMU trasera y nivel de agua por ESP-NOW, canal 1.
- **SlaveEsp:** adquisición de IMU y microSD, con agua fija al 100% supuesto
  en las pruebas actuales. Transmite 65 bytes cada 20 ms y recibe diagnóstico
  de 250 bytes y calibración de 76 bytes; registra sin esperar GPS. El modo
  opcional de agua real usa RS-485/relé, desactivado en este perfil.
- **Servicio UDP auxiliar:** los dos nodos contienen un cliente opcional cuyos
  parámetros se definen en menuconfig. La IP de destino es fija, `192.168.4.1`,
  y el puerto es 5000 por defecto, configurable. No hay un receptor de esos datagramas en el árbol
  actual; la adquisición, el cálculo y ESP-NOW se ejecutan sin conectividad
  celular ni nube.

Los pines, protocolos y estados actuales deben contrastarse con
[`hardware/README.md`](../../hardware) y
[`docs/protocolos/`](../protocolos). No uses las imágenes para
cablear la unidad sin revisar el mapa de pines vigente.
