# Módulo de cálculo LTR

`ltr_module.c` implementa el LTR firmado, el límite de aceleración lateral
admisible, una estimación filtrada del peralte y el cálculo dinámico por
momentos. El módulo no lee sensores ni decide los colores de la pantalla;
`main.c` prepara las entradas y usa los resultados para determinar el riesgo.

## Tipos y unidades

`ltr_config_t` contiene `cg_height_m` (altura del centro de gravedad),
`track_width_m` (vía lateral o distancia entre ejes para el cálculo
longitudinal), `gravity_m_s2` y límites de saturación `minimum_value` /
`maximum_value`. Todas las distancias están en metros y aceleraciones en
m/s².

`ltr_result_t` devuelve `valid`, el roll en grados, la aceleración de entrada,
la aceleración efectiva, el resultado bruto y el valor limitado al intervalo
de la configuración.

`bank_estimator_t` mantiene el ángulo estimado y el estado del filtro pasa-bajos
en radianes. Debe conservarse entre actualizaciones; inicialícese en cero al
reiniciar la sesión o cambiar perfil.

## Funciones públicas

| Función | Parámetros y retorno | Uso y efecto |
|---|---|---|
| `ltr_calculate(config, roll_deg, lateral_accel_m_s2, result)` | Configuración, roll (grados), aceleración lateral lineal y salida; devuelve `bool`. | Calcula `ay_efectiva = ay*cos(roll) + g*sin(roll)` y `LTR = 2*h*ay_efectiva/(vía*g)`. Rechaza punteros/valores no finitos o parámetros físicos no positivos; limita `value` a min/max, conservando el valor sin limitar en `raw_value`. La aceleración de entrada ya excluye gravedad: no restarla de nuevo. |
| `ltr_max_safe_lateral_accel(config, roll_deg, ltr_limit, max_accel_m_s2)` | Configuración, roll, límite positivo de magnitud LTR y salida; devuelve `bool`. | Calcula la aceleración lateral máxima antes de rebasar el límite en cualquiera de los sentidos. Si el roll ya consume el umbral, devuelve éxito con salida cero. |
| `ltr_estimate_bank_angle(vx_mps, yaw_rate_rps, ay_mps2, speed_valid, dt_s, state)` | Velocidad longitudinal, tasa de guiñada, aceleración lateral, validez de velocidad, paso temporal y estado persistente; devuelve `bool`. | Para velocidad válida ≥3 m/s calcula el objetivo del ángulo por aceleración centrípeta; con velocidad inválida el objetivo tiende a cero. Aplica pasa-bajos de constante de tiempo fija 0,5 s. Acepta `dt_s` entre 1 y 20 ms; ante entrada inválida reinicia el estado y devuelve `false`. |
| `ltr_calculate_dynamic(config, roll_deg, lateral_accel_m_s2, chassis_moment_Nm, slosh_moment_Nm, total_mass_kg, result)` | Modelo estático, roll, aceleración, momentos de chasis/oleaje, masa total y salida; devuelve `bool`. | Calcula el momento combinado sobre `masa*g*vía`, lo convierte a LTR firmado y limita al rango configurado. Los momentos deben estar en N·m y la masa en kg. |

`LTR_DEG_TO_RAD` convierte grados a radianes. En el Master, la gravedad es
9,80665 m/s² y la salida está limitada a [-1, 1]. La vía, el CG y la gravedad
son parámetros físicos: una vía mayor reduce el LTR; un CG más alto lo aumenta.
No ajustar estos parámetros solo para reducir alertas: medirlos en el vehículo
y validar resultados con ensayos controlados.

## Integración y restricciones

`calculate_telemetry()` calcula el LTR por separado para cada IMU válida y
elige la mayor magnitud estática. Si el modelo dinámico del fluido no está
disponible, marca degradación y vuelve a un resultado estático. El LTR
longitudinal reutiliza la misma función con la distancia entre ejes como
`track_width_m`.

No usar `ltr_calculate_dynamic()` con momentos incompletos o masa no positiva.
El estado de peralte solo debe tener un escritor; actualmente lo administra la
tarea de sensores del Master.
