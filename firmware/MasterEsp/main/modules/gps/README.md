# GPS del master

Este módulo reutiliza el parser NMEA, la UART y la validación GPS. `gps_module` ejecuta la recepción en una tarea y publica una copia coherente de la última muestra; los pines y criterios se editan en `driver/gps_config.h`.

La velocidad GPS solo se utiliza en telemetría cuando RMC y GGA son recientes, válidas y coinciden en época; además, GGA debe reportar fix, al menos cuatro satélites y HDOP dentro del límite configurado. La muestra y la velocidad crudas del GPS no se modifican.

`main.c` combina esa velocidad validada con las muestras nuevas de aceleración lineal de la IMU frontal a través de `gps_imu_fusion.c`. Si la IMU no está disponible o su muestra ya no es reciente, se conserva la velocidad GPS validada sin corrección. La fusión solo la corrige a cero cuando la velocidad GPS no supera 1 km/h y la aceleración lineal se mantiene en 0.20 m/s² o menos durante al menos 1 segundo. Una IMU aparentemente quieta no reemplaza una velocidad GPS superior a 1 km/h.

La velocidad corregida se usa para la telemetría/riesgo; la validez del fix, la posición, la hora y la muestra GPS que leen otros módulos siguen proviniendo del snapshot original. El estado de la fusión y las velocidades GPS cruda/corregida se muestran en el log `GPS/IMU`. Este criterio es experimental: no integra aceleración para estimar velocidad durante la marcha ni sustituye una validación con referencia externa.
