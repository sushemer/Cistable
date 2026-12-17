# Modelo de oleaje del líquido

`pendulum_module.c` contiene las ecuaciones reutilizables para simulación de
péndulo físico y para estimar parámetros equivalentes de un tanque elíptico
parcialmente lleno. No adquiere sensores. `main.c` activa el modelo solo cuando
el nivel queda entre los umbrales configurados; con tanque supuesto lleno al
100% el oleaje queda inactivo por defecto.

## Tipos del módulo

- `pendulum_measurement_t`: masa (kg), distancia pivote-centro de masa (m),
  gravedad (m/s²) y periodo medido (s).
- `pendulum_inertia_result_t`: validez, inercias respecto al pivote y centro de
  masa (kg·m²) y frecuencia angular (rad/s).
- `pendulum_model_t`: masa, longitud pivote-CG, gravedad y coeficiente de
  amortiguamiento. La longitud y masa deben ser positivas; el amortiguamiento
  debe ser finito.
- `pendulum_state_t`: ángulo/velocidad angular y estado cinemático del centro
  del fluido, además de aceleraciones y momentos laterales/longitudinales.
  `angle_rad` y `angular_rate_rad_s` son el estado integrado.
- `trammel_params_t`: geometría equivalente del modelo de Trammel: `bp_m`,
  `ap_m`, masa móvil `mp_kg`, masa restante `mf_kg`, posición `bf_m`,
  frecuencia natural `omega_n_rad_s` y `is_valid`.

## Funciones públicas

| Función | Parámetros y retorno | Uso y efecto |
|---|---|---|
| `pendulum_estimate_inertia(measurement, result)` | Medición física y salida; devuelve `bool`. | Usa el periodo observado para calcular `I_pivote = T²*m*g*d/(4π²)` y `I_CG = I_pivote - m*d²`. Rechaza datos no positivos/no finitos y resultados de inercia en CG negativos. |
| `pendulum_simulate_step(model, state, inertia_about_pivot_kg_m2, dt_s)` | Modelo, estado mutable, inercia en pivote y paso (s); devuelve `bool`. | Simula un paso sin inclinación ni aceleración del vehículo; delega en la simulación general con roll y aceleración cero. |
| `pendulum_simulate_vehicle_step(model, state, inertia_about_pivot_kg_m2, chassis_roll_rad, lateral_accel_m_s2, dt_s)` | Modelo, estado, inercia, roll del chasis (rad), aceleración lateral (m/s²), paso (s); devuelve `bool`. | Integra aceleración angular con gravedad, aceleración del vehículo y amortiguamiento usando Euler semiimplícito. Estado inválido o paso no positivo produce `false`. |
| `pendulum_lateral_acceleration(model, state, inertia_about_pivot_kg_m2, chassis_roll_rad, lateral_accel_m_s2, acceleration_m_s2)` | Modelo, estado, inercia, roll, aceleración y salida; devuelve `bool`. | Calcula la aceleración lateral del cuerpo del péndulo relativa al chasis. Inicializa salida en cero antes de validar. |
| `pendulum_period_from_inertia(model, inertia_about_pivot_kg_m2)` | Modelo e inercia; devuelve periodo en segundos o `NAN`. | Calcula el periodo de pequeña oscilación. |
| `pendulum_compute_trammel_params(fill_ratio, semi_axis_a_m, semi_axis_b_m, liquid_mass_kg, out)` | Fracción volumétrica 0–1, semiejes elípticos (m), masa líquida (kg) y salida; devuelve `bool`. | Aproxima la masa móvil/restante y longitudes equivalentes de oleaje. Solo admite fracción entre 0,05 y 0,95, semiejes y masa positivos, y razón de semiejes entre 0,5 y 2,5. Si no es válido, el llamador puede usar longitudes de respaldo. |

`PENDULUM_PI` es π. La frecuencia natural de Trammel usa gravedad
9,80665 m/s². Las expansiones polinómicas que estiman proporciones de masa y
longitud son parte del ajuste matemático: modificarlas cambia la respuesta
dinámica y requiere volver a validar con medidas físicas.

## Parámetros que usa el Master

En **Cisterna LTR → Ajustes avanzados → Oleaje**, el Master define:

| Parámetro | Default | Efecto |
|---|---:|---|
| Entrada de oleaje | 10% de volumen | Nivel al que se activa el modelo parcial. |
| Salida inferior | 5% | Límite bajo con histéresis; reduce cambios repetidos cerca del umbral. |
| Salida superior | 75% | Desactiva el péndulo por encima de ese llenado. |
| Amortiguamiento lateral/longitudinal | 0,070 / 0,070 | Mayor coeficiente atenúa más rápido la oscilación. |
| Longitud lateral/longitudinal de respaldo | 0,50 / 1,00 m | Solo se usa cuando la geometría equivalente no es válida. |
| Amortiguamiento de respaldo | 0,600 | Se aplica al modelo simple, no al damping por razón modal de Trammel. |

En el flujo actual la fuente de agua por defecto supone el tanque lleno al
100%, por encima del umbral superior. Para validar oleaje real, usar una escala
de sensor y dimensiones medidas, comprobar que el estado de llenado corresponde
a volumen (no asumir que la lectura cruda del transductor es porcentaje de
volumen) y comparar con ensayos instrumentados.
