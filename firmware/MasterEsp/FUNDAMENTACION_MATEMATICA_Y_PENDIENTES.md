# Fundamentación matemática, implementación y pendientes

Este documento describe las ecuaciones implementadas en MasterEsp, sus
supuestos y los parámetros físicos que deben medirse en el montaje.
Las referencias bibliográficas se conservan como antecedentes del modelo.

## Estado del código

| Elemento | Implementación actual | Límite o pendiente |
|---|---|---|
| LTR por equilibrio de momentos | `ltr_calculate`, proyección de aceleración y límite [-1,1] | Centro de gravedad, trocha y signos requieren medición |
| Riesgo de pantalla, SD y UDP | Estado del Master compartido; añade desconocido | El Slave no calcula LTR y no declara seguro por omisión |
| Calibración inicial | Ventana continua de estabilidad por IMU; 3 s por defecto, configurable, sin esperar GPS | Estabilidad inercial no demuestra reposo ni nivelación |
| GPS tardío/perdido | Velocidad actual aceptada cuando es válida; desconocida al perderla | No hay velocidad inercial de respaldo durante la marcha |
| Volumen elíptico | `water_liters`, porcentaje por volumen | Falta confirmar capacidad útil y dimensiones |
| Parámetros de Trammel | Polinomios `bp`, `ap`, `mp`, `mf` y frecuencia dependiente de llenado | Ajustes y dominio deben verificarse con la geometría real |
| Integración lateral | Aproximación con d=bp e I=mp*bp² | No es la ecuación elíptica no lineal completa |
| Amortiguamiento | 2*zeta*omega, con zeta configurable | No está identificado en el tanque con sus mamparos |
| Momento dinámico | `ltr_calculate_dynamic`, momento de chasis y líquido | Acoplamiento aproximado, sin validar físicamente |
| Peralte | `ltr_estimate_bank_angle`, GPS y gyro con aceleración seleccionada para riesgo | Supone marcos/signos compatibles; no prueba por sí solo peralte real |
| Modo de llenado parcial | Condición de entrada, límite inferior y superior configurables | Se exige el umbral de entrada en cada evaluación; Master usa volumen y Slave escala del sensor |
| Longitudinal/olas | Péndulo longitudinal y bandera por razón geométrica | No implementa todas las ondas viajeras ni impactos de los artículos |
| Configuración 0x2D | Ambos nodos validan/aplican su subconjunto en RAM | Sin persistencia NVS ni asistente inicial de medidas |
| Registro por componente | SD trasera, tiempos relativos, calidad, eventos y descartes | Frontal a 10 Hz; no captura cada reporte interno de su IMU |

## LTR y validez numérica

El cálculo base usa:

```text
ay_efectiva = ay*cos(roll) + g*sin(roll)
LTR_raw = 2*h_CG*ay_efectiva/(trocha*g)
LTR = limitar(LTR_raw, -1, 1)
```

El BNO085 entrega aceleración lineal; no se vuelve a restar gravedad antes de
llamar al módulo. La interpretación de ejes y signos debe comprobarse en banco.
La proyección no constituye una garantía de conservadurismo para toda maniobra.

Las lecturas y los parámetros se comprueban antes de usarlos. El módulo LTR
conserva sus ecuaciones y su límite de salida. Si falla el cálculo dinámico,
el respaldo prioriza el LTR frontal válido; si no existe, utiliza el trasero.
Un estado con datos esenciales incompletos no se presenta como seguro.

Los umbrales siguen siendo 0,35 para advertencia lateral, 0,45 longitudinal y
0,80 crítico. La alerta lateral utiliza la mayor magnitud entre el LTR
estático, dinámico y previsto, con el mismo estado en pantalla y registros.
La clasificación es un índice del modelo, no una probabilidad
medida de volcadura. Durante el tare o sin suficientes entradas se indica
calibración/datos parciales. Las entradas esenciales incompletas o un cálculo
degradado impiden verde. El agua al 100% supuesto es el modo actual aceptado;
su origen queda en los registros y no bloquea verde por sí mismo.

## Modelo lateral y frecuencia

`pendulum_compute_trammel_params` ya calcula polinomios de geometría y masa.
El código acepta fracción de llenado 0,05–0,95 y razón a/b de 0,5–2,5, y rechaza
resultados inválidos. Tener un dominio comprobado por software no valida los
coeficientes para esta cisterna.

La frecuencia declarada por los parámetros de Trammel es `omega²=g*bp/ap²`.
El modelo integrado utiliza:

```text
d = bp
I = mp*bp²
damping = 2*zeta*omega_Trammel
theta_ddot = -(m*d/I)*(g*sin(theta+phi) + ay*cos(theta+phi))
             - damping*theta_dot
theta_dot += theta_ddot*dt
theta += theta_dot*dt
```

La frecuencia de pequeño ángulo del integrador resulta `omega²=g/bp`; no
coincide en general con la frecuencia usada para el amortiguamiento. La
identificación de masas, frecuencias y amortiguamiento del tanque está pendiente.
El integrador no representa la trayectoria elíptica no lineal completa.

## Peralte, tiempo y velocidad

El estimador usa `asin((v*gyro_z-ay)/g)` con la aceleración seleccionada para
riesgo, que puede incorporar el término `v*gyro_z`. El paso temporal se obtiene
del reloj compartido con el integrador del péndulo y se limita a 1–20 ms.
Con velocidad menor de 3 m/s el objetivo del filtro vuelve a cero.

El límite de velocidad usa un radio de giro supuesto, configurable y de 45 m
por defecto. La condición de alerta exige velocidad GPS válida mayor de 5 km/h
y superior al límite calculado; no exige detectar un giro real.

## Modo de llenado parcial

El Master exige un nivel de al menos el umbral de entrada y menor que el
superior; además evalúa la salida inferior cuando el modo estaba activo.
Con los valores predeterminados, un nivel del 7% no mantiene el modo activo,
aunque el límite inferior esté configurado al 5%. El Slave conserva su
condición de selección con entrada estrictamente superior al umbral.
La configuración valida `0 <= inferior <= entrada < superior <= 100`.
Con el agua fija al 100%, el modelo parcial permanece desactivado.

## Parámetros físicos pendientes

La capacidad indicada es 1200–1500, todavía sin confirmar sus unidades ni el
volumen útil. Una elipse completa con
semiejes de 1,10 y 0,62 m y longitud de 3,04 m da aproximadamente 6513 L. Falta
confirmar unidades (litros/galones), medidas interiores y volumen útil. No se
eligió una capacidad real entre esas referencias ni se reajustó el volumen a
una cifra supuesta.

La batalla compilada sigue en 3,80 m, frente a 3,92 m en la documentación de
referencia. Trocha, CG vacío/lleno, masa del vehículo y amortiguamiento son
parámetros provisionales. Deben verificarse con la unidad antes de interpretar
los umbrales como límites reales. La configuración recibida por 0x2D queda en
RAM y se pierde al reiniciar; no hay todavía perfiles persistentes de camión.
El botón de la pantalla cambia la imagen, no las dimensiones físicas.

## 5. Referencias bibliográficas

1. Shin, D., Woo, S., & Park, M. (2021). *Rollover Index for Rollover Mitigation
   Function of Intelligent Commercial Vehicle's Electronic Stability Control*.
   **Electronics**, 10(21), 2605. Secs. 2.1, 2.3, 3; Ecs. (1)--(3).
2. Zheng, X.-L., Li, X.-S., & Ren, Y.-Y. (2012). *Equivalent Mechanical Model for
   Lateral Liquid Sloshing in Partially Filled Tank Vehicles*. **Mathematical Problems
   in Engineering**, Article 162825. Secs. 2--4; Ecs. (2.7), (3.13), (3.18), (4.6),
   (4.8), (4.9).
3. Li, X.-S., Zheng, X.-L., Ren, Y.-Y., Wang, Y.-N., & Cheng, Z.-Q. (2013). *Study on
   Driving Stability of Tank Trucks Based on Equivalent Trammel Pendulum for Liquid
   Sloshing*. **Discrete Dynamics in Nature and Society**, Article 659873. Secs. 2--4;
   Ecs. (17), (21), (24), (26)--(30), (39).
4. Dodge, F. T. (2000). *The New “Dynamic Behavior of Liquids in Moving Containers”*.
   Southwest Research Institute, actualización de NASA SP-106. Caps. 1--3, en particular
   Sec. 1.2, Sec. 1.6 y Ecs. (2.16), (2.22), (3.15).
5. Referencias históricas citadas por los trabajos: Abramson (1966), *The Dynamic
   Behavior of Liquids in Moving Containers*, NASA SP-106; Salem, *Rollover Stability of
   Partially Filled Heavy-Duty Elliptical Tankers Using Trammel Pendulums*; y trabajos
   CFD/FLUENT citados por Zheng et al.

