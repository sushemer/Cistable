# Protocolo compartido de red

Este directorio contiene las definiciones que deben coincidir entre los nodos
de `firmware/VF/`:

- [`network_protocol.h`](network_protocol.h): encabezados, comandos,
  estructuras de estado, banderas y funciones de codificación/validación para
  reportes UDP y comandos de ApEsp.
- [`network_client.h`](network_client.h): interfaz del cliente que usan los
  nodos para buscar el punto de acceso y enviar telemetría.

Este protocolo UDP no es el paquete `TankPayload` de ESP-NOW. El formato
ESP-NOW entre Master y Slave se declara en
[`../MasterEsp/main/tank_payload.h`](../MasterEsp/main/tank_payload.h) y debe
conservar su tamaño de 17 bytes.

Al modificar una estructura o constante compartida, compila ApEsp, MasterEsp y
SlaveEsp y actualiza [`docs/protocolos/`](../../../docs/protocolos/README.md).
