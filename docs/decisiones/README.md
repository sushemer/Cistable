# Historial de decisiones técnicas

Este registro consolida las decisiones y su evolución a partir de los talleres
y reportes del proyecto. Los documentos de Drive describen distintas etapas:
cuando una propuesta histórica difiera de la implementación, prevalece la
arquitectura vigente en [`firmware/`](../../firmware), sin
reinterpretar el código desde los diagramas.

## ADR-001: procesamiento local sin dependencia de nube

- **Estado:** vigente.
- **Antecedentes:** Taller 4 (9 de septiembre de 2026), Taller 5 (23 de
  septiembre de 2026) y Taller 8 (10 de noviembre de 2026).

**Contexto.** El sistema se utilizará en unidades de bomberos de Tijuana,
incluidas zonas donde puede no haber cobertura celular. Una pérdida de señal o
una dependencia de servicios remotos no debe impedir la adquisición de
sensores, el cálculo local ni la presentación de información al operador.

**Decisión.** Mantener en los ESP32 el procesamiento de sensores y la
telemetría necesaria para la operación local. No requerir red celular, conexión
a Internet, nube ni base de datos remota para iniciar el sistema o ejecutar sus
funciones embarcadas. El código inicia además un cliente Wi-Fi/UDP que busca
un servicio local externo; su ausencia no impide ESP-NOW ni el cálculo local.
El receptor de ese tráfico no está incluido en este repositorio.

**Consecuencias.** El comportamiento principal debe seguir disponible sin
cobertura externa. La sincronización o exportación de registros, si se añade,
será complementaria y no bloqueará la función local.

## ADR-002: dos nodos y enlace ESP-NOW entre cabina y cisterna

- **Estado:** vigente en la arquitectura de producción.
- **Antecedentes:** evolución de las alternativas de los talleres 4 y 5 a la
  arquitectura distribuida del taller 8 y la prueba de ESP-NOW documentada en
  Drive.

**Contexto.** El taller 4 comparó una IMU en cabina con una alternativa de
varias IMU bajo el chasis enlazadas por RS-485 a lo largo de aproximadamente
6–8 m. El recorrido expuesto bajo la unidad podría dañarse por lavado a
presión, agua, lodo, vibración, ramas o escombros. En las pruebas de concepto
del taller 5 se compararon BLE, Wi-Fi/UDP y ESP-NOW; los registros a 60 m
mostraron pérdidas para los enlaces probados, distancia muy superior al
recorrido de unos 4–8 m considerado entre nodos en el vehículo. El taller 8
planteó dos ESP32-S3, uno en cabina y otro en cisterna.

**Decisión.** Separar las responsabilidades entre **MasterEsp** en cabina y
**SlaveEsp** en cisterna, y enlazarlos por **ESP-NOW en el canal 1**. Así se
evita tender el enlace de datos entre nodos por debajo del chasis. El RS-485
se conserva para el tramo local del sensor de nivel hacia el nodo de cisterna;
no es el enlace entre Master y Slave.

**Consecuencias y compatibilidad.** El paquete actual `RearSensorPayload`
mide **65 bytes** e incluye el cuerpo `TankPayload` de 17 bytes. Algunos documentos y diagramas del
respaldo muestran paquetes anteriores de 29 bytes, dos IMU traseras u otras
configuraciones. Esos formatos son históricos y no deben usarse para modificar
el firmware vigente. El código conserva también una ruta local auxiliar
Wi-Fi/UDP hacia un servicio externo; no reemplaza el enlace entre nodos y su
receptor no está incluido aquí. Antes de cambiar el protocolo, contrasta
[`docs/protocolos/`](../protocolos) con los dos extremos actuales.

## ADR-003: ESP32-S3 en lugar del ESP32 clásico o Raspberry Pi 5

- **Estado:** ESP32-S3 es la decisión de diseño; MasterEsp usa ese objetivo.
  El `sdkconfig` activo de SlaveEsp todavía selecciona ESP32 clásico.
- **Antecedentes:** comparativa `Dispositivos/ESP32s/ESP32s.docx` y pruebas de
  concepto del taller 5.

**Contexto.** La adquisición requiere periféricos integrados, bajo consumo y
respuesta predecible. La Raspberry Pi 5 ofrece más capacidad para modelos
computacionalmente pesados, pero añade Linux, mayor consumo y un arranque más
largo; el ESP32 clásico dispone de menos GPIO y funciones vectoriales que la
variante S3.

**Decisión.** Usar ESP32-S3 por el equilibrio entre capacidad, GPIO, buses
periféricos y ejecución con FreeRTOS. La planificación de tareas permite
organizar el muestreo y la interfaz sin depender de un sistema operativo de
propósito general; no constituye por sí sola una certificación de tiempo real
duro.

**Evidencia y límites.** El taller 5 registra un intervalo de **250–400 ms**
para el inicio del enlace ESP-NOW en aquella prueba, frente a intervalos
mayores observados para las otras alternativas probadas. Es un resultado de
esa configuración, no una garantía del tiempo de arranque en frío de cualquier
versión del producto. El menor consumo frente a Raspberry Pi 5 es un criterio
comparativo, no una medición de consumo de la unidad instalada. En el estado
actual MasterEsp está configurado para ESP32-S3 y SlaveEsp para ESP32 clásico;
por tanto, la decisión todavía no está aplicada de forma uniforme. El pinout
físico debe verificarse y la compilación no sustituye las pruebas en las placas
reales.

## ADR-004: buses de sensores y adquisición local

- **Estado:** parcialmente implementado; prevalece el cableado documentado por
  cada firmware actual.
- **Antecedentes:** talleres 5 y 8, y reportes de ESP32, cableado y sensor de
  nivel.

**Decisión de diseño.** Evitar conflictos entre periféricos mediante buses SPI
independientes cuando la placa y los dispositivos lo requieran. El sensor
hidrostático QDY30A se consulta localmente desde SlaveEsp por RS-485/Modbus RTU
y su alimentación se conmuta mediante un relé. La lectura GPS se valida por
calidad y vigencia; la IMU ayuda al cálculo dinámico al combinar la velocidad
GPS con la velocidad angular de guiñada para estimar aceleración lateral. La
IMU no sustituye al GPS ni convierte por sí sola una velocidad inválida en una
válida.

**Correspondencia con el firmware vigente.**

| Nodo | Implementación documentada |
|---|---|
| MasterEsp | `SPI2_HOST` para la pantalla y `SPI3_HOST` para la BNO085 frontal. GPS6MV2 por UART2. |
| SlaveEsp | BNO08x en `SPI2_HOST`, microSD en `SPI3_HOST`; objetivo activo ESP32 clásico según `sdkconfig`. Por defecto `NODE_WATER_MODE=3`: agua fija al 100% supuesto, sin sensor/relé. Modo real opcional: QDY30A por UART2/RS-485, Modbus RTU a 9600 baudios, 8N1, dirección 1 y registro `0x0004`; GPIO del relé configurable. |

El taller 8 contiene una asignación preliminar de pines que no coincide en
todas las señales con el firmware actual. En particular, no se debe inferir
que SlaveEsp utilice `SPI3_HOST` para la IMU: su README vigente describe
`SPI2_HOST` para la IMU y `SPI3_HOST` para la microSD.
Consulta los mapas actuales en
[`MasterEsp/README.md`](../../firmware/MasterEsp) y
[`SlaveEsp/README.md`](../../firmware/SlaveEsp).

## ADR-005: alimentación automotriz y selección de conductores

- **Estado:** criterio de diseño pendiente de confirmación en el montaje final.
- **Antecedentes:** `Dispositivos/Cables/Cables.docx` y
  `Dispositivos/Alimentación/Alimentación.docx`.

**Decisión de cableado.**

- Tomar como fuente la red automotriz nominal de **12 V**.
- Usar cable automotriz de cobre, multifilar y flexible **14 AWG** para la
  alimentación principal a los nodos. El recorrido largo previsto es de
  **6–8 m**; considerar el recorrido de ida y retorno al dimensionar caída de
  tensión, fusible y conectores.
- Usar reguladores Buck automotrices para obtener los rieles requeridos de
  **5 V y 3,3 V**. La selección final debe confirmar aislamiento, corriente,
  disipación y protección frente a transitorios; no asumir que una propuesta
  del taller ya está instalada.
- Para el tramo diferencial RS-485, considerar par trenzado apantallado
  **22 AWG**, con impedancia característica de **100–120 Ω**. Mantener el
  blindaje y la terminación de acuerdo con el diseño eléctrico, la topología y
  los extremos físicos del bus. Alejar el recorrido de bombas, alternador,
  sirena y conductores de potencia cuando sea posible.

El cable de 22 AWG no reemplaza el alimentador principal de 14 AWG. Para el
QDY30A se debe revisar primero el cable suministrado por su fabricante y
confirmar el tendido real antes del montaje.

## ADR-006: unidad de referencia para medidas

- **Estado:** referencia de ingeniería; verificar en la unidad antes de
  fabricar soportes o fijar umbrales.
- **Antecedentes:** `Medidas/Fire Car.xlsx` y
  `Dispositivos/Alimentación/Alimentación.docx`.

Se adopta como referencia la unidad **Navistar MV607 SBA**, con sistema
eléctrico nominal de **12 V**. La planilla registra una cisterna de
**1.200–1.500 con unidad por confirmar**, de **220 cm** de diámetro, **124 cm** de alto y **304 cm**
de largo, y una distancia entre ejes de **392 cm**. Las medidas se usan como
datos de diseño iniciales, no como una inspección certificada de cada vehículo.
La unidad de capacidad y el volumen útil siguen pendientes; no se convierten a
litros ni galones por suposición. El volumen geométrico del modelo no confirma
la capacidad útil del tanque instalado.

## Fuentes y control de versiones

Este historial sintetiza antecedentes de Taller 4 (alternativas), Taller 5
(prueba de concepto), Taller 8 (arquitectura), la comparativa de ESP32, los
reportes de cables y alimentación y la hoja de medidas de Fire Car. Los
diagramas de arquitectura se conservan en
[`../arquitectura/`](../arquitectura) con una nota sobre las
diferencias respecto de la implementación actual.

Cuando una decisión cambie, añade su estado, fecha, evidencia y consecuencia
para el firmware o el montaje. No sustituyas la descripción del código
vigente por una propuesta histórica del respaldo.
