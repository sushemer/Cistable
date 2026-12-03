# Prototipos de IMU archivados

Esta carpeta agrupa las pruebas exploratorias de BNO08x que antes estaban bajo
`sensores/IMU/`. Son proyectos independientes y sus pines, bibliotecas y
algoritmos no representan necesariamente la configuración vigente.

- [`DEF 1 IMU en C++ con Adafruit/`](DEF%201%20IMU%20en%20C%2B%2B%20con%20Adafruit/README.md):
  prototipo C++ con una configuración de varias IMU.
- [`Pruebas1/`](Pruebas1/README.md): variante experimental C++.
- Las carpetas `DEF 1 IMU en C con rinku404`, `Prueba lectura en C` y
  `Prueba lectura en C - 1 sensor` conservan otros proyectos ESP-IDF en C.

La BNO085 frontal de producción se integra en
[`firmware/VF/MasterEsp/`](../../../../../firmware/VF/MasterEsp/README.md);
la IMU del nodo de cisterna, en
[`firmware/VF/SlaveEsp/`](../../../../../firmware/VF/SlaveEsp/README.md).
