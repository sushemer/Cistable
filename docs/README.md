# Documentación del proyecto

Esta carpeta contiene antecedentes, decisiones y descripciones transversales.

Para el comportamiento exacto del firmware prevalece la documentación de
[`firmware/`](../firmware) y de cada proyecto activo.

- [`GUIA_USO_REPOSITORIO.md`](GUIA_USO_REPOSITORIO.md): ramas, revisión y
  contribuciones.
- [`modelo-a.md`](modelo-a.md): antecedente de un modelo provisional separado
  del firmware activo; sus hipótesis no son la configuración de Prueba-Final.
- [`MasterEsp/`](../firmware/MasterEsp/): configuración del Master.
- [`SlaveEsp/`](../firmware/SlaveEsp/): configuración del Slave.
- [`tools/analisis_serial/`](../tools/analisis_serial/): captura del monitor serial y Excel.
- [`tools/analisis_microsd/`](../tools/analisis_microsd/): análisis opcional de la microSD.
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
