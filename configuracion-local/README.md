# Configuración local

Esta carpeta está reservada para notas y ajustes específicos de cada equipo de
desarrollo. No guardar aquí contraseñas reales, claves privadas, direcciones
MAC sensibles ni archivos de configuración generados.

## Plantilla disponible

La plantilla versionada está en [`.env.example`](../.env.example). Cópiala como
`.env` únicamente en el entorno local y sustituye los valores de ejemplo por
los que correspondan:

```text
WIFI_SSID=nombre_de_red
WIFI_PASSWORD=cambiar_esto
MASTER_MAC=AA:BB:CC:DD:EE:FF
TRASERO_MAC=AA:BB:CC:DD:EE:00
```

Los proyectos ESP-IDF no cargan automáticamente este archivo: revisa la
configuración de cada aplicación antes de asumir que una variable se aplica al
firmware. Las credenciales y parámetros privados no deben incluirse en
commits, capturas de pantalla ni registros compartidos.
