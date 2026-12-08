# Ejemplo histórico de conectividad Wi-Fi

Esta carpeta conserva un ejemplo de inicialización del controlador Wi-Fi y
configuración de conectividad local con ESP-IDF. Es material de prueba y no
forma parte del firmware activo de Cistable.

## Compilación y ejecución

Con el entorno ESP-IDF configurado, abre esta carpeta como proyecto y ejecuta:

```powershell
idf.py menuconfig
idf.py build
idf.py -p COMx flash monitor
```

Configura en `menuconfig` los valores requeridos por el ejemplo y reemplaza
`COMx` por el puerto serie de la placa. Los registros de esta prueba describen
solo el comportamiento del ejemplo; para el intercambio de producción entre
MasterEsp y SlaveEsp consulta [`docs/protocolos/`](../../../../docs/protocolos/).
