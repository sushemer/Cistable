# Significado de los símbolos de la pantalla

Los símbolos indican **datos que faltan o que no se pueden utilizar**. No
confirman por sí solos que un componente esté averiado físicamente.

Los avisos de componentes aparecen **arriba a la derecha**, sin texto junto
al icono, sin marcas de correcto y sin parpadeo. Los componentes disponibles
no llevan símbolo. Si hay varios avisos, se agrupan sin dejar huecos.

## Qué significa cada símbolo

| Símbolo | Componente | Significado |
|---|---|---|
| ![GPS, versión negra](recursos/leyenda/gps.png) ![GPS, versión blanca](recursos/leyenda/gps_blanco.png) | **GPS** | No hay velocidad GPS utilizable. Puede faltar una posición válida, haber baja calidad o estar vencida la lectura. La velocidad aparece como `-- km/h`, no como cero. |
| ![Enlace, versión negra](recursos/leyenda/enlace.png) ![Enlace, versión blanca](recursos/leyenda/enlace_blanco.png) | **Enlace con el Slave** | No se reciben datos recientes y compatibles del nodo trasero. Puede faltar recepción o llegar un formato que el Master no puede utilizar. |
| ![IMU frontal, versión negra](recursos/leyenda/imu_frontal.png) ![IMU frontal, versión blanca](recursos/leyenda/imu_frontal_blanco.png) | **IMU frontal, conectada al Master** | Faltan lecturas válidas y vigentes de orientación, aceleración o giro. La marca sobre la cabina distingue la medición frontal. |
| ![IMU trasera, versión negra](recursos/leyenda/imu_trasera.png) ![IMU trasera, versión blanca](recursos/leyenda/imu_trasera_blanco.png) | **IMU trasera, conectada al Slave** | El Slave entrega datos compatibles, pero su IMU no aporta una lectura utilizable. La marca sobre el tanque distingue la medición trasera. |
| ![Triángulo, versión negra](recursos/leyenda/triangulo.png) ![Triángulo, versión blanca](recursos/leyenda/triangulo_blanco.png) | **Aviso general del cálculo** | La evaluación está incompleta por una causa que no representan los otros símbolos; por ejemplo, un cálculo degradado. Este aviso aparece **arriba a la izquierda**, cuando no hay un aviso específico de componente que explique la limitación. |

Las imágenes de esta guía son **PNG con transparencia, sin fondo gris**, obtenidos
de los mismos mapas alfa que utiliza el firmware. Cada pareja muestra el mismo
símbolo en negro y en blanco para leerlo sobre fondos claros u oscuros. Se usan
imágenes Markdown normales, sin depender de etiquetas HTML del visor.

En la pantalla, los cuatro símbolos de componentes usan máscaras transparentes
`A8` guardadas en el código C. El triángulo usa `LV_SYMBOL_WARNING` de la fuente
LVGL Montserrat de 20 px. Se colorean según el panel; no se cargan estos PNG del README.
El gris del panel `VIGILANDO` pertenece al estado de evaluación incompleta;
no forma parte de la imagen del símbolo.

## Cuándo se usa negro o blanco

Con la paleta predeterminada, los símbolos usan blanco o negro para contrastar
con el panel. En **Cisterna LTR → 5. Pantalla → Colores (RGB hexadecimal)** se
pueden personalizar: comparten el color de texto configurado para cada estado.

| Fondo de la pantalla | Color de los símbolos visibles |
|---|---|
| Gris, evaluación incompleta | **Blanco**. |
| Rojo, `PELIGRO` | **Blanco**, si además falta algún dato. |
| Amarillo, `PRECAUCIÓN` | **Negro**, si además falta algún dato. |
| Verde, `SEGURO` | **No aparecen símbolos de aviso**, porque la evaluación está completa. |

Esta regla también se aplica al triángulo general. Las parejas negra/blanca
de este README son dos presentaciones del mismo aviso, para leerlo en cualquier
tema del visor. En la LCD aparece una sola, según el color configurado para el estado.

## Cómo distinguir el enlace de la IMU trasera

- **Sin datos del Slave:** aparece el símbolo de enlace. Se oculta el de la
  IMU trasera porque no se conoce su estado; una lectura anterior no demuestra
  que siga funcionando.
- **El Slave responde, pero su IMU no entrega lecturas válidas:** aparece
  únicamente el símbolo de la IMU trasera.
- **El Slave reinició:** el Master conserva la referencia trasera completada.
  Los avisos de enlace o IMU permanecen mientras falten lecturas utilizables;
  desaparecen al recuperarse los datos. No se solicita reiniciar ambos nodos.

El estado del enlace usa el plazo de recepción del firmware: el icono no mide
intensidad de señal ni detecta instantáneamente una desconexión.

## Relación con el color de la pantalla

| Color y estado | Qué representa |
|---|---|
| Verde, `SEGURO` | Evaluación completa con riesgo calculado bajo. |
| Amarillo, `PRECAUCIÓN` | Advertencia calculada con las mediciones disponibles. |
| Rojo, `PELIGRO` | Riesgo alto calculado. |
| Gris | Calibración pendiente, falta de mediciones o evaluación incompleta; el mensaje central indica el estado. |

**El color indica el riesgo; el símbolo identifica qué datos faltan.** Puede
haber `PELIGRO` sin iconos si los sensores funcionan y detectan riesgo. También
puede aparecer amarillo o rojo junto al símbolo GPS si las IMU ya aportan
evidencia de peligro aunque no haya velocidad disponible.

Durante la calibración inicial, una IMU que entrega muestras mientras reúne su
referencia no se marca como averiada por esa espera. La indicación central
`CALIBRANDO` explica lo pendiente.

## Agua y microSD

- El agua se mantiene al **100% fijo supuesto**; no hay un icono de sensor de
  agua en este modo.
- La LCD no recibe el estado de la microSD y no muestra un icono de tarjeta.
  La ausencia de ese aviso no confirma que se estén guardando registros.

## Código de referencia

- [Estados y visibilidad de los símbolos](component_status.h).
- [Posición, color y mensajes de la interfaz](interface.c).
- [Recursos gráficos de los cuatro componentes](recursos/component_icons.c).
- [Documentación general de la pantalla](README.md).
