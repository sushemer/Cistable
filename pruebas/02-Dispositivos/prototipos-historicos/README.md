# Prototipos históricos de dispositivos

Esta carpeta conserva proyectos exploratorios reubicados para separar el
material antiguo de la línea de producción. No se eliminó código fuente,
configuración de compilación ni evidencia asociada.

## Sensores trasladados

- [`Agua`](sensores/agua/README.md): ensayos de lectura analógica y RS-485.
- [`GPS`](sensores/GPS/README.md): notas de prototipos GPS.
- [`IMU`](sensores/IMU/README.md): pruebas de BNO08x y variantes de firmware.

Cada aplicación ESP-IDF debe abrirse y compilarse desde su propia carpeta. Los
pines y dependencias de estos prototipos no son necesariamente compatibles con
el firmware vigente. Para el cableado de producción, consulta
[`../../../hardware/README.md`](../../../hardware/README.md).
