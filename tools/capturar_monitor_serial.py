"""Muestra y guarda el monitor serial del Master (o de un nodo que reenvíe sus líneas @MASTER).

Guarda en una carpeta por ensayo:
  monitor.log       copia exacta de todo lo recibido (respaldo)
  diagnostico.csv   IMU frontal, GPS, velocidad, agua, LTR y riesgo (Master)
  imu_trasera.csv   cada paquete del Slave recibido por el Master
  calibracion.csv   estado de la calibración inicial de ambas IMU
  monitor.csv       contadores de líneas perdidas/errores del monitor
  mensajes.csv      cualquier otro texto del puerto (avisos, reinicios...)

Ctrl+C termina la captura. Si el cable se desconecta o la placa se reinicia,
el script espera y se vuelve a conectar solo.
Después: python tools/analisis_serial/generar_excel.py <carpeta>
"""
import argparse
from datetime import datetime
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent / 'analisis_serial'))
from formato_monitor import EscritorCSV, log_a_csv  # noqa: E402


def listar_puertos():
    from serial.tools import list_ports
    puertos = list(list_ports.comports())
    if not puertos:
        print('No se encontró ningún puerto serial. Revise el cable USB.')
    for p in puertos:
        print(f'{p.device:10} {p.description}')


def abrir(serial, puerto, baudios):
    conexion = serial.Serial(port=None, baudrate=baudios, timeout=0.2)
    conexion.dtr = conexion.rts = False  # no reiniciar la placa al abrir
    conexion.port = puerto
    conexion.open()
    return conexion


def capturar(args, serial):
    carpeta = args.salida
    carpeta.mkdir(parents=True, exist_ok=False)
    pendiente, numero = b'', 0
    ultimo_estado = time.monotonic()

    def procesar(linea_bytes):
        nonlocal numero
        numero += 1
        texto = linea_bytes.decode('utf-8', errors='replace')
        hora = datetime.now().isoformat(sep=' ', timespec='milliseconds')
        tipo = escritor.linea(numero, texto, hora)
        if args.ocultar_datos and tipo in ('diagnostico', 'imu_trasera', 'calibracion', 'monitor'):
            return
        sys.stdout.write(texto if texto.endswith('\n') else texto + '\n')

    with (carpeta / 'monitor.log').open('xb') as log, EscritorCSV(carpeta) as escritor:
        conexion, avisado = None, False
        print(f'Guardando en {carpeta.resolve()}  (Ctrl+C para terminar)', file=sys.stderr)
        try:
            while True:
                if conexion is None:
                    try:
                        conexion = abrir(serial, args.puerto, args.baudios)
                        print(f'[captura] Conectado a {args.puerto}', file=sys.stderr)
                        avisado = False
                    except (serial.SerialException, OSError) as error:
                        if not avisado:
                            print(f'[captura] Esperando {args.puerto} ({error}). '
                                  '¿Está abierto en otro programa o desconectado?', file=sys.stderr)
                            avisado = True
                        time.sleep(1)
                        continue
                try:
                    bloque = conexion.read(max(1, min(conexion.in_waiting, 65536)))
                except (serial.SerialException, OSError) as error:
                    print(f'\n[captura] Se perdió la conexión ({error}). Reintentando...', file=sys.stderr)
                    conexion.close()
                    conexion = None
                    continue
                if bloque:
                    log.write(bloque)
                    log.flush()
                    pendiente += bloque
                    *lineas, pendiente = pendiente.split(b'\n')
                    for linea in lineas:
                        procesar(linea + b'\n')
                if args.ocultar_datos and time.monotonic() - ultimo_estado >= 5:
                    c = escritor.conteo
                    print(f'[captura] diagnóstico {c["diagnostico"]}  IMU trasera {c["imu_trasera"]}  '
                          f'calibración {c["calibracion"]}  dañadas {c["error"]}', file=sys.stderr)
                    ultimo_estado = time.monotonic()
        except KeyboardInterrupt:
            pass
        finally:
            if pendiente:
                procesar(pendiente)
            if conexion is not None:
                conexion.close()
    c = escritor.conteo
    print(f'\nCaptura guardada en {carpeta.resolve()}\n'
          f'  diagnóstico: {c["diagnostico"]}  IMU trasera: {c["imu_trasera"]}  calibración: {c["calibracion"]}  '
          f'mensajes: {c["mensaje"]}  líneas dañadas: {c["error"]}', file=sys.stderr)
    if not c['diagnostico']:
        print('Aviso: no llegó ninguna línea @MASTER de diagnóstico. Revise menuconfig '
              '(6. Monitor serial del Master) y el puerto.', file=sys.stderr)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--puerto', help='Puerto del nodo conectado a la laptop, por ejemplo COM7')
    parser.add_argument('--baudios', type=int, default=921600,
                        help='Igual que la consola del firmware: 921600 en sdkconfig.defaults del Master '
                             '(el USB nativo del S3 ignora este valor)')
    parser.add_argument('--salida', type=Path,
                        default=Path('capturas') / ('ensayo_' + datetime.now().strftime('%Y%m%d_%H%M%S')),
                        help='Carpeta nueva para este ensayo (por defecto capturas/ensayo_FECHA_HORA)')
    parser.add_argument('--ocultar-datos', action='store_true',
                        help='No mostrar las líneas @MASTER en pantalla; solo avisos y un conteo cada 5 s')
    parser.add_argument('--listar', action='store_true', help='Mostrar los puertos disponibles y salir')
    parser.add_argument('--desde-log', type=Path,
                        help='No abrir el puerto: convertir a CSV un .log ya guardado (p. ej. de idf.py monitor)')
    args = parser.parse_args(argv)
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(errors='replace')
    if args.desde_log:
        if args.salida.exists() and any(args.salida.iterdir()):
            parser.error('La carpeta de salida ya tiene archivos; indique otra con --salida.')
        conteo = log_a_csv(args.desde_log, args.salida)
        print(f'CSV generados en {args.salida.resolve()}: {conteo}')
        return 0
    try:
        import serial
        import serial.tools.list_ports  # noqa: F401
    except ImportError:
        parser.error('Falta pyserial: ejecute  python -m pip install pyserial')
    if args.listar:
        listar_puertos()
        return 0
    if not args.puerto:
        parser.error('Indique --puerto (use --listar para ver los disponibles).')
    if args.baudios <= 0:
        parser.error('Los baudios deben ser positivos.')
    if args.salida.exists():
        parser.error(f'La carpeta {args.salida} ya existe; use otro nombre para no sobrescribir un ensayo.')
    capturar(args, serial)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
