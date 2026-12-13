# Ensayo histórico de conectividad Wi-Fi

Este registro conserva una prueba exploratoria de conectividad Wi-Fi entre
dos puntos del campus, a una distancia aproximada de 50 m. Durante el ensayo
se observó una degradación progresiva de la señal, pérdidas de paquetes y una
desconexión al llegar al punto final. Los niveles registrados pasaron de
aproximadamente -39 dBm a valores cercanos a -95 dBm.

Los mensajes originales de consola se conservaron sin cambios en
[`resultado_wifi.txt`](resultado_wifi.txt). La prueba es un antecedente y no
representa el enlace de producción: MasterEsp y SlaveEsp intercambian sus
datos principales por ESP-NOW en el canal 1. El código de producción mantiene
además una ruta auxiliar de reporte Wi-Fi/UDP, documentada en
[`docs/protocolos/`](../../../docs/protocolos/).
