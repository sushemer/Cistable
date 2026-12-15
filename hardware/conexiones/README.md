# Diagramas de conexiones anteriores

Estas imágenes corresponden a una propuesta anterior y no definen el cableado
del montaje actual. Sus símbolos identifican IMU3000, GPS SIM28ML, una LCD distinta
y regulador LD1117D12; el firmware actual utiliza BNO08x por SPI, pantalla ST7796S
y microSD trasera. El regulador previsto para alimentación es XL4015 a 5 V.
El dibujo del Slave tampoco incorpora la microSD.

Los GPIO predeterminados de cada nodo y la revisión del cableado S3 están en
[MasterEsp](../../firmware/MasterEsp/README.md) y
[SlaveEsp](../../firmware/SlaveEsp/README.md).
Consultar las [señales configurables](../README.md) y las placas reales antes de
actualizar estos esquemas. Se conservan las imágenes como antecedentes.

## MasterEsp

![Diagrama de conexiones del nodo MasterEsp](Master.png)

## SlaveEsp

![Diagrama de conexiones del nodo SlaveEsp](Slave.png)

Comprueba que las masas sean comunes cuando corresponda y que los niveles
eléctricos de sensores, relés y transceptores sean compatibles con la placa.
