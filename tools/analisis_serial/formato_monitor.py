"""Formato de las líneas ``@MASTER {JSON}`` y su conversión a CSV.

Lo comparten ``capturar_monitor_serial.py`` (durante la captura) y
``generar_excel.py`` (al procesar). Solo se usan las líneas ``@MASTER``:
contienen los datos del Master (IMU frontal, GPS, LTR, calibración) y los
paquetes que el Master recibió del Slave (IMU trasera). Cualquier otro texto
del puerto, incluido lo que imprima un nodo receptor por su cuenta, queda en
el ``.log`` y en ``mensajes.csv`` sin mezclarse con los datos.

Los nombres de las columnas siguen los campos de
``firmware/MasterEsp/main/serial_monitor.c``. Si el firmware agrega un campo,
hay que añadirlo aquí.
"""
from __future__ import annotations

import csv
from datetime import datetime, timezone
import json
import math
from pathlib import Path
import re

PREFIJO = '@MASTER '
ANSI = re.compile(r'\x1b\[[0-?]*[ -/]*[@-~]')

# Columnas comunes al inicio de cada CSV.
BASE = ['linea', 'hora_pc', 'received_us']

# Campos (ruta dentro del JSON -> columna) por tipo de línea.
_IMU_F = ['sample_us', 'flags', 'roll_deg', 'pitch_deg', 'yaw_deg', 'ax', 'ay', 'az', 'gx', 'gy', 'gz']
_GPS = ['rmc_received_us', 'gga_received_us', 'rmc_time_ms', 'gga_time_ms', 'latitude_deg', 'longitude_deg',
        'speed_kmh', 'hdop', 'rmc_age_ms', 'gga_age_ms', 'epoch_skew_ms', 'satellites', 'fix_quality',
        'validation_state', 'flags']
_RES = ['front_roll_deg', 'front_pitch_deg', 'rear_roll_deg', 'rear_pitch_deg', 'front_ay', 'rear_ay',
        'ltr_static', 'ltr_dynamic', 'bank_deg', 'suspension_deg', 'pitch_ltr', 'predicted_pitch_ltr',
        'max_safe_speed_kmh', 'min_turn_radius_m', 'critical_ltr_threshold', 'water_cm', 'water_gallons']
_CAL = ['state', 'reason', 'last_reset_reason', 'samples', 'window_ms', 'resets', 'roll_zero_deg', 'pitch_zero_deg']

CAMPOS = {
    'diagnostico': (
        [(k, k) for k in ['boot_id', 'sequence', 'master_us', 'risk', 'sensor_quality', 'utc_valid']]
        + [('utc', 'utc')]
        + [(k, k) for k in ['speed_kmh', 'ltr_signed', 'ltr_abs', 'ltr_predicted', 'ay_effective_ms2',
                            'roll_avg_deg', 'pitch_avg_deg', 'water_level_pct', 'front_calibration',
                            'rear_calibration', 'result_flags', 'stationary_ms']]
        + [('imu_frontal.' + k, 'imu_' + k) for k in _IMU_F]
        + [('gps.' + k, 'gps_' + k) for k in _GPS]
        + [('resultados.' + k, k) for k in _RES]),
    'imu_trasera': [(k, k) for k in ['boot_id', 'sequence', 'sent_us', 'orientation_us', 'acceleration_us',
                                     'flags', 'roll_deg', 'pitch_deg', 'ax', 'ay', 'az', 'water_reading']]
                   + [('legacy', 'legacy')],
    'calibracion': [(k, k) for k in ['boot_id', 'epoch', 'master_us', 'gps_state', 'rear_timestamped',
                                     'rear_restart_hold', 'config_valid']]
                   + [('frontal.' + k, 'front_' + k) for k in _CAL]
                   + [('trasera.' + k, 'rear_' + k) for k in _CAL],
    'monitor': [('dropped', 'dropped'), ('errors', 'errors')],
}
ARCHIVOS = {'diagnostico': 'diagnostico.csv', 'imu_trasera': 'imu_trasera.csv',
            'calibracion': 'calibracion.csv', 'monitor': 'monitor.csv'}
MENSAJES = 'mensajes.csv'
COLUMNAS = {tipo: BASE + [col for _, col in campos] for tipo, campos in CAMPOS.items()}
COLUMNAS_MENSAJES = ['linea', 'hora_pc', 'tipo', 'texto']


def _valor(registro, ruta):
    valor = registro
    for parte in ruta.split('.'):
        if not isinstance(valor, dict):
            return None
        valor = valor.get(parte)
    return valor


def _celda(valor):
    """Número finito o texto vacío. Nunca inventa un valor."""
    if isinstance(valor, bool):
        return int(valor)
    if isinstance(valor, (int, float)):
        return valor if math.isfinite(valor) else ''
    return ''


def _utc(registro):
    partes = registro.get('utc')
    if registro.get('utc_valid') != 1 or not isinstance(partes, list) or len(partes) != 6:
        return ''
    try:
        return datetime(*[int(p) for p in partes], tzinfo=timezone.utc).strftime('%Y-%m-%d %H:%M:%S')
    except (TypeError, ValueError):
        return ''


def interpretar(texto):
    """Devuelve (tipo, fila) para una línea @MASTER válida, ('mensaje', texto) o ('error', motivo)."""
    limpio = ANSI.sub('', texto).strip()
    if not limpio:
        return None, None
    pos = limpio.find(PREFIJO)
    if pos < 0:
        return 'mensaje', limpio
    try:
        registro, _ = json.JSONDecoder(parse_constant=lambda _: None).raw_decode(limpio[pos + len(PREFIJO):].lstrip())
    except ValueError:
        return 'error', 'Trama @MASTER cortada o dañada: ' + limpio[:300]
    tipo = registro.get('tipo') if isinstance(registro, dict) else None
    legacy = tipo == 'imu_trasera_legacy'
    if legacy:
        tipo = 'imu_trasera'
    if tipo not in CAMPOS:
        return 'error', 'Tipo @MASTER desconocido: ' + limpio[:300]
    fila = {'received_us': _celda(registro.get('received_us'))}
    for ruta, columna in CAMPOS[tipo]:
        if columna == 'utc':
            fila[columna] = _utc(registro)
        elif columna == 'legacy':
            fila[columna] = int(legacy)
        else:
            fila[columna] = _celda(_valor(registro, ruta))
    return tipo, fila


class EscritorCSV:
    """Escribe un CSV por tipo de dato y vacía el búfer en cada línea.

    Si la laptop se apaga o se desconecta el cable, lo escrito hasta ese
    momento queda guardado. Los CSV usan UTF-8 con BOM para que Excel muestre
    bien los acentos.
    """

    def __init__(self, carpeta: Path):
        self.carpeta = Path(carpeta)
        self.archivos, self.escritores = {}, {}
        self.conteo = {tipo: 0 for tipo in CAMPOS}
        self.conteo.update(mensaje=0, error=0)
        for tipo, nombre in list(ARCHIVOS.items()) + [('mensaje', MENSAJES)]:
            columnas = COLUMNAS_MENSAJES if tipo == 'mensaje' else COLUMNAS[tipo]
            archivo = (self.carpeta / nombre).open('x', encoding='utf-8-sig', newline='')
            escritor = csv.DictWriter(archivo, fieldnames=columnas, extrasaction='ignore')
            escritor.writeheader()
            self.archivos[tipo], self.escritores[tipo] = archivo, escritor

    def linea(self, numero, texto, hora_pc=''):
        tipo, dato = interpretar(texto)
        if tipo is None:
            return None
        self.conteo[tipo] += 1
        if tipo in ('mensaje', 'error'):
            fila = {'linea': numero, 'hora_pc': hora_pc, 'tipo': tipo, 'texto': dato}
            tipo = 'mensaje'
        else:
            fila = {'linea': numero, 'hora_pc': hora_pc, **dato}
        self.escritores[tipo].writerow(fila)
        self.archivos[tipo].flush()
        return tipo

    def cerrar(self):
        for archivo in self.archivos.values():
            archivo.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.cerrar()


def log_a_csv(log: Path, carpeta: Path):
    """Convierte un .log ya guardado (por ejemplo, de idf.py monitor) en los CSV."""
    carpeta.mkdir(parents=True, exist_ok=True)
    with EscritorCSV(carpeta) as escritor, Path(log).open(encoding='utf-8', errors='replace', newline='') as entrada:
        for numero, texto in enumerate(entrada, 1):
            escritor.linea(numero, texto)
    return escritor.conteo
