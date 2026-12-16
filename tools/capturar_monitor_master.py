"""Muestra y guarda todo el monitor del Master. Ctrl+C termina la captura."""
import argparse
import codecs
from datetime import datetime
from pathlib import Path
import sys


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--puerto',required=True,help='Puerto del Master, por ejemplo COM7')
    parser.add_argument('--baudios',type=int,default=115200,help='Igual que la consola UART; USB nativo no usa esta tasa física')
    parser.add_argument('--salida',type=Path,default=Path('master_'+datetime.now().strftime('%Y%m%d_%H%M%S')+'.log'))
    args=parser.parse_args(argv)
    if args.baudios<=0:parser.error('Los baudios deben ser positivos.')
    try:
        import serial
    except ImportError:
        parser.error('Falta pyserial: use Python de ESP-IDF o ejecute python -m pip install pyserial.')
    if hasattr(sys.stdout,'reconfigure'):sys.stdout.reconfigure(errors='replace')
    try:
        # xb evita sobrescribir una captura anterior. El archivo conserva los bytes recibidos.
        with args.salida.open('xb') as output:
            port=serial.Serial(port=None,baudrate=args.baudios,timeout=1)
            port.dtr=port.rts=False
            port.port=args.puerto
            decoder=codecs.getincrementaldecoder('utf-8')(errors='replace')
            with port:
                try:
                    while True:
                        chunk=port.read(max(1,min(port.in_waiting,4096)))
                        if not chunk:continue
                        output.write(chunk);output.flush()
                        sys.stdout.write(decoder.decode(chunk));sys.stdout.flush()
                except KeyboardInterrupt:
                    pass
                finally:
                    sys.stdout.write(decoder.decode(b'',final=True));sys.stdout.flush()
        print(f'Captura guardada: {args.salida.resolve()}',file=sys.stderr)
        return 0
    except OSError as error:
        print(f'No se pudo completar la captura: {error}',file=sys.stderr)
        return 1


if __name__=='__main__':
    raise SystemExit(main())
