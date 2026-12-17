# Pruebas de calibración del modelo Cistable

Esta carpeta contiene tres registros CSV de corridas sucesivas y una gráfica
resumen. Cada prueba se realizó después de modificar variables del modelo
matemático para acercar la calibración a valores adecuados. El objetivo fue
comparar la distribución de estados y seguir ajustando los parámetros, no
demostrar por sí sola que exista un conjunto óptimo o que el sistema esté
validado para uso operativo.

![Distribución de estados de riesgo en las tres pruebas](Risk_states.png)

## Archivos de resultados

| Corrida | Archivo | Muestras | Verde (estado 0) | Amarillo (estado 1) | Rojo (estado 2) |
|---|---|---:|---:|---:|---:|
| Prueba 1 | [`Test1.csv`](Test1.csv) | 12 278 | 9460 (77,0%) | 2514 (20,5%) | 304 (2,5%) |
| Prueba 2 | [`Test2.csv`](Test2.csv) | 14 632 | 13 589 (92,9%) | 947 (6,5%) | 96 (0,7%) |
| Prueba 3 | [`Test3.csv`](Test3.csv) | 13 145 | 12 314 (93,7%) | 799 (6,1%) | 32 (0,2%) |

Los porcentajes se redondean a una décima, por lo que su suma puede diferir
ligeramente de 100%. Los CSV contienen las columnas de tiempo GPS, velocidad,
LTR firmado/absoluto/predicho, aceleración lateral efectiva, roll/pitch,
porcentaje de agua, estado de riesgo y calidad de sensores.

## Lectura de la comparación

En cada corrida se ajustaron variables del modelo con el propósito de
encontrar valores óptimos; los nombres y valores exactos ajustados no están
incluidos como metadatos en estos CSV. No se debe atribuir el cambio porcentual
a una constante específica sin recuperar el registro de configuración
utilizado en cada prueba. Para reproducir la comparación, guardar junto con
cada captura la configuración de menuconfig y el commit del firmware.

La proporción de amarillo y rojo disminuye entre los tres archivos y la de
verde aumenta. Esto describe únicamente las muestras capturadas y los
parámetros usados en esas corridas: una reducción de alertas no demuestra por
sí misma que los umbrales sean más correctos. Validar las medidas físicas,
calidad de sensores y resultados contra una referencia independiente antes de
considerar cualquier valor definitivo.
