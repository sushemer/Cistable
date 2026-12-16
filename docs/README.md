# Documentación del proyecto

Esta carpeta contiene antecedentes, decisiones y descripciones transversales.

Para el comportamiento exacto del firmware prevalece la documentación de
[`firmware/`](../firmware) y de cada proyecto activo.

- [`GUIA_USO_REPOSITORIO.md`](GUIA_USO_REPOSITORIO.md): ramas, revisión y
  contribuciones.
- [`modelo-a.md`](modelo-a.md): antecedente de un modelo provisional separado
  del firmware activo; sus hipótesis no son la configuración de Prueba-Final.
- [`MasterEsp/README.md`](../firmware/MasterEsp/README.md): configuración del Master.
- [`SlaveEsp/README.md`](../firmware/SlaveEsp/README.md): configuración del Slave.
- [`tools/analisis_serial/README.md`](../tools/analisis_serial/README.md): captura del monitor serial y Excel.
- [`tools/analisis_microsd/README.md`](../tools/analisis_microsd/README.md): análisis opcional de la microSD.
- [`arquitectura/README.md`](arquitectura): arquitectura vigente y
  diagramas conceptuales recuperados de los talleres.
- [`decisiones/README.md`](decisiones): historial ADR, evidencia,
  estado de cada decisión y diferencias respecto al firmware.
- [`protocolos/README.md`](protocolos): formatos y parámetros de
  comunicación.

Los diagramas de contexto, secuencia y estados están en
[`arquitectura/`](arquitectura). Las medidas y criterios de
cableado del vehículo de referencia se resumen en
[`hardware/README.md`](../hardware).
