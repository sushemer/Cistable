"""Genera analisis.xlsx a partir de la carpeta de un ensayo capturado por monitor serial.

Uso:
    python tools/analisis_serial/generar_excel.py capturas/ensayo_20261216_101500

Lee los CSV que dejó capturar_monitor_serial.py (o los crea a partir de
monitor.log si faltan) y escribe analisis.xlsx en la misma carpeta, con un
resumen, gráficas, recorrido GPS y las tablas de datos. Solo necesita Python 3
y openpyxl (python -m pip install openpyxl); no hace falta tener Excel.

El informe no recalcula el LTR ni el riesgo: muestra lo que calculó el firmware.
"""
from __future__ import annotations

import argparse
import csv
from datetime import datetime
import math
from pathlib import Path
import statistics
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from formato_monitor import ARCHIVOS, MENSAJES, log_a_csv  # noqa: E402

RIESGO = {0: 'SEGURO', 1: 'PRECAUCIÓN', 2: 'PELIGRO', 3: 'INCOMPLETO / CALIBRANDO'}
GPS_ESTADO = {0: 'sin datos', 1: 'sin fix', 2: 'degradado', 3: 'válido', 4: 'vencido'}
CAL_ESTADO = {0: 'esperando', 1: 'reuniendo muestras', 2: 'lista'}
COLORES = ['1F77B4', 'D62728', '2CA02C', 'FF7F0E']
COLOR_RIESGO = {0: 'C6EFCE', 1: 'FFEB9C', 2: 'FFC7CE', 3: 'D9D9D9'}
SIN_DATOS = 'Sin datos'


# ---------------------------------------------------------------- lectura

def _numero(texto):
    if texto is None or texto == '':
        return None
    try:
        valor = float(texto)
    except ValueError:
        return texto
    if not math.isfinite(valor):
        return None
    return int(valor) if valor.is_integer() and abs(valor) < 2**53 and '.' not in texto and 'e' not in texto.lower() else valor


def leer_csv(ruta: Path, texto=('hora_pc', 'utc', 'tipo', 'texto')):
    if not ruta.exists():
        return []
    with ruta.open(encoding='utf-8-sig', newline='') as archivo:
        return [{k: (v if k in texto else _numero(v)) for k, v in fila.items()} for fila in csv.DictReader(archivo)]


def es_num(valor):
    return isinstance(valor, (int, float)) and not isinstance(valor, bool)


# ---------------------------------------------------------------- tiempo y derivados

def asignar_tiempo(tablas):
    """Eje común tiempo_s con el reloj del Master (received_us).

    Si el Master se reinicia su reloj vuelve a empezar; los tramos se
    concatenan uno tras otro sin inventar el tiempo que estuvo apagado.
    """
    filas = sorted((f for t in tablas.values() for f in t if es_num(f.get('received_us'))),
                   key=lambda f: f['linea'])
    arranque, inicio, ultimo, desplazamiento, tramos = 1, None, None, 0.0, []
    for fila in filas:
        rx = fila['received_us']
        if ultimo is not None and rx < ultimo - 1_000_000:  # reloj reiniciado
            tramos.append((arranque, inicio, ultimo))
            desplazamiento += (ultimo - inicio) / 1e6
            arranque, inicio = arranque + 1, None
        if inicio is None:
            inicio = rx
        ultimo = max(rx, ultimo) if ultimo is not None and rx >= ultimo - 1_000_000 else rx
        fila['arranque'] = arranque
        fila['tiempo_s'] = round(desplazamiento + (rx - inicio) / 1e6, 4)
    if inicio is not None:
        tramos.append((arranque, inicio, ultimo))
    return tramos


def distancia_m(a, b):
    r = 6371008.8
    la1, la2 = math.radians(a[0]), math.radians(b[0])
    dla, dlo = la2 - la1, math.radians(b[1] - a[1])
    h = math.sin(dla / 2) ** 2 + math.cos(la1) * math.cos(la2) * math.sin(dlo / 2) ** 2
    return 2 * r * math.asin(min(1.0, math.sqrt(h)))


def recorrido(diagnostico, separacion_s, max_kmh):
    puntos, vistos, anterior, tramo = [], set(), None, 0
    for fila in diagnostico:
        lat, lon = fila.get('gps_latitude_deg'), fila.get('gps_longitude_deg')
        if fila.get('gps_validation_state') != 3 or not es_num(lat) or not es_num(lon) or 'tiempo_s' not in fila:
            continue
        if not (-90 <= lat <= 90 and -180 <= lon <= 180) or (lat == 0 and lon == 0):
            continue
        clave = (fila['arranque'], fila.get('gps_rmc_received_us'))
        if clave in vistos:
            continue  # mismo fix repetido en varios diagnósticos
        vistos.add(clave)
        t = fila['tiempo_s'] - (fila.get('gps_rmc_age_ms') or 0) / 1000
        d, nuevo = None, anterior is None
        if anterior:
            dt = t - anterior['tiempo_s']
            d = distancia_m((anterior['lat'], anterior['lon']), (lat, lon))
            nuevo = (fila['arranque'] != anterior['arranque'] or dt <= 0 or dt > separacion_s
                     or d / dt * 3.6 > max_kmh)
        if nuevo:
            tramo, d = tramo + 1, None
        punto = {'tramo': tramo, 'tiempo_s': round(t, 3), 'utc': fila.get('utc') or '', 'lat': lat, 'lon': lon,
                 'vel': fila.get('gps_speed_kmh'), 'dist': d, 'linea': fila['linea'], 'arranque': fila['arranque']}
        puntos.append(punto)
        anterior = punto
    return puntos


def radio(trasera):
    """Saltos y repeticiones de secuencia del Slave (por arranque del Master y del Slave)."""
    previo = None
    for fila in trasera:
        fila['perdidos'] = fila['repetido'] = fila['reinicio_slave'] = None
        seq, boot = fila.get('sequence'), fila.get('boot_id')
        if not es_num(seq) or not es_num(boot):
            continue
        if previo and previo[0] == fila.get('arranque'):
            if previo[1] != boot:
                fila['reinicio_slave'] = 1
            else:
                delta = (seq - previo[2]) & 0xFFFFFFFF
                fila['repetido'] = int(delta == 0 or delta >= 0x80000000)
                fila['perdidos'] = delta - 1 if 0 < delta < 0x80000000 else 0
                if fila['repetido']:
                    continue
        previo = (fila.get('arranque'), boot, seq)


# ---------------------------------------------------------------- Excel

def generar(carpeta: Path, salida: Path, separacion_s=3.0, max_kmh=180.0):
    try:
        from openpyxl import Workbook
        from openpyxl.chart import Reference, ScatterChart, Series
        from openpyxl.styles import Alignment, Font, PatternFill
        from openpyxl.utils import get_column_letter
    except ImportError:
        raise SystemExit('Falta openpyxl: ejecute  python -m pip install openpyxl')

    if not (carpeta / ARCHIVOS['diagnostico']).exists():
        log = carpeta / 'monitor.log'
        if not log.exists():
            raise SystemExit(f'No hay CSV ni monitor.log en {carpeta}.')
        log_a_csv(log, carpeta)
    tablas = {tipo: leer_csv(carpeta / nombre) for tipo, nombre in ARCHIVOS.items()}
    mensajes = leer_csv(carpeta / MENSAJES)
    diag, trasera, cal, mon = (tablas[k] for k in ('diagnostico', 'imu_trasera', 'calibracion', 'monitor'))
    if not diag and not trasera:
        raise SystemExit('La captura no tiene líneas @MASTER de diagnóstico ni de IMU trasera. '
                         'Revise menuconfig → 6. Monitor serial del Master y vuelva a capturar.')
    tramos = asignar_tiempo(tablas)
    radio(trasera)
    puntos = recorrido(diag, separacion_s, max_kmh)
    for fila in diag:
        r = fila.get('risk')
        fila['riesgo'] = RIESGO.get(r, '') if es_num(r) else ''
        g = fila.get('gps_validation_state')
        fila['gps_estado'] = GPS_ESTADO.get(g, '') if es_num(g) else ''

    wb = Workbook()
    titulo = Font(bold=True, size=14)
    encabezado = PatternFill('solid', fgColor='1F4E78')
    texto_blanco = Font(bold=True, color='FFFFFF')

    def hoja_tabla(nombre, filas, columnas, nota=''):
        ws = wb.create_sheet(nombre)
        ws.append(columnas)
        for celda in ws[1]:
            celda.font, celda.fill = texto_blanco, encabezado
            celda.alignment = Alignment(horizontal='center', wrap_text=True)
        for fila in filas:
            ws.append([fila.get(c) for c in columnas])
        ws.freeze_panes = 'B2'
        if filas:
            ws.auto_filter.ref = f'A1:{get_column_letter(len(columnas))}{len(filas) + 1}'
        for i, c in enumerate(columnas, 1):
            ws.column_dimensions[get_column_letter(i)].width = max(10, min(40, len(c) + 2))
            muestra = next((f.get(c) for f in filas if f.get(c) not in (None, '')), None)
            if isinstance(muestra, float):
                for (celda,) in ws.iter_rows(min_row=2, min_col=i, max_col=i):
                    celda.number_format = '0.000'
        if nota:
            ws.cell(row=1, column=len(columnas) + 2, value=nota).font = Font(italic=True, color='7F7F7F')
        return ws

    # ---------- Resumen
    ws = wb.active
    ws.title = 'Resumen'
    ws['A1'] = 'Resumen del ensayo'
    ws['A1'].font = titulo
    ws['A2'] = f'Carpeta: {carpeta.resolve().name}    Generado: {datetime.now():%Y-%m-%d %H:%M}'
    ws['A2'].font = Font(italic=True, color='7F7F7F')
    filas_resumen = []

    def metrica(nombre, valor, nota='', formato=None):
        filas_resumen.append((nombre, SIN_DATOS if valor is None else valor, nota, formato))

    def col(filas, clave):
        return [f[clave] for f in filas if es_num(f.get(clave))]

    def maximo(valores, absoluto=False):
        valores = [abs(v) for v in valores] if absoluto else valores
        return max(valores) if valores else None

    horas = [f['hora_pc'] for t in tablas.values() for f in t if f.get('hora_pc')]
    duracion = sum((fin - ini) / 1e6 for _, ini, fin in tramos) if tramos else None
    periodos = [b['received_us'] - a['received_us'] for a, b in zip(diag, diag[1:])
                if a.get('arranque') == b.get('arranque') and es_num(a.get('received_us')) and es_num(b.get('received_us'))]
    periodo = statistics.median(periodos) / 1000 if periodos else None
    gps_ok = sum(1 for f in diag if f.get('gps_validation_state') == 3)
    dist = sum(p['dist'] for p in puntos if p['dist'])
    ref_lista = next((f['tiempo_s'] for f in diag if f.get('front_calibration') == 2 and f.get('rear_calibration') == 2
                      and 'tiempo_s' in f), None)

    metrica('Inicio de la captura (hora laptop)', min(horas) if horas else None)
    metrica('Fin de la captura (hora laptop)', max(horas) if horas else None)
    metrica('Duración con datos del Master (s)', round(duracion, 1) if duracion is not None else None,
            'Suma de tramos; no cuenta el tiempo que el Master estuvo apagado', '0.0')
    metrica('Reinicios del Master durante la captura', max(0, len(tramos) - 1))
    metrica('Diagnósticos recibidos', len(diag), 'Una línea por periodo configurado en menuconfig')
    metrica('Periodo típico del diagnóstico (ms)', periodo, 'Mediana entre diagnósticos', '0')
    metrica('Diagnósticos con GPS válido (%)', gps_ok / len(diag) if diag else None, '', '0.0%')
    metrica('Fixes GPS distintos', len(puntos))
    metrica('Distancia observada con GPS (m)', round(dist, 1) if puntos else None,
            'Excluye cortes de GPS; no es la distancia total recorrida', '0.0')
    metrica('Velocidad máxima utilizada (km/h)', maximo(col(diag, 'speed_kmh')), 'Velocidad que usó el Master', '0.0')
    metrica('Velocidad GPS máxima (km/h)', maximo(col(diag, 'gps_speed_kmh')), 'Lectura cruda del GPS', '0.0')
    metrica('LTR máximo (|ltr_abs|)', maximo(col(diag, 'ltr_abs'), True), 'LTR que se muestra en pantalla', '0.000')
    metrica('LTR estático máximo', maximo(col(diag, 'ltr_static'), True), '', '0.000')
    metrica('LTR dinámico máximo', maximo(col(diag, 'ltr_dynamic'), True), '', '0.000')
    metrica('LTR previsto máximo', maximo(col(diag, 'ltr_predicted'), True), '', '0.000')
    umbral = next((f['critical_ltr_threshold'] for f in diag if es_num(f.get('critical_ltr_threshold'))), None)
    metrica('Umbral crítico de LTR', umbral, 'Configurado en menuconfig', '0.00')
    metrica('Referencias IMU listas (s)', ref_lista, 'Primer diagnóstico con ambas calibraciones listas', '0.0')
    perdidos = sum(f['perdidos'] or 0 for f in trasera)
    metrica('Paquetes IMU trasera recibidos', len(trasera))
    metrica('Paquetes IMU trasera perdidos (saltos de secuencia)', perdidos if trasera else None,
            'Puede ser el enlace ESP-NOW o la captura serial')
    metrica('Paquetes IMU trasera repetidos', sum(f['repetido'] or 0 for f in trasera) if trasera else None)
    metrica('Reinicios del Slave', sum(f['reinicio_slave'] or 0 for f in trasera) if trasera else None)
    metrica('Líneas del monitor descartadas (dropped)', maximo(col(mon, 'dropped')), 'Máximo reportado por el Master')
    metrica('Errores del monitor (errors)', maximo(col(mon, 'errors')))
    metrica('Líneas dañadas en la captura', sum(1 for m in mensajes if m.get('tipo') == 'error'), 'Ver hoja Mensajes')

    ws.append([])
    ws.append(['Métrica', 'Valor', 'Nota'])
    inicio_tabla = ws.max_row
    for nombre, valor, nota, formato in filas_resumen:
        ws.append([nombre, valor, nota])
        if formato and es_num(valor):
            ws.cell(row=ws.max_row, column=2).number_format = formato
    for celda in ws[inicio_tabla]:
        celda.font, celda.fill = texto_blanco, encabezado

    # Tiempo en cada estado de riesgo
    ws.append([])
    ws.append(['Estado de riesgo', 'Diagnósticos', '% del total', 'Tiempo aprox. (s)'])
    for celda in ws[ws.max_row]:
        celda.font, celda.fill = texto_blanco, encabezado
    total = sum(1 for f in diag if es_num(f.get('risk')))
    for codigo, nombre in RIESGO.items():
        n = sum(1 for f in diag if f.get('risk') == codigo)
        ws.append([f'{codigo} = {nombre}', n, n / total if total else None,
                   round(n * periodo / 1000, 1) if periodo else None])
        ws.cell(row=ws.max_row, column=3).number_format = '0.0%'
        ws.cell(row=ws.max_row, column=1).fill = PatternFill('solid', fgColor=COLOR_RIESGO[codigo])
    ws.append([])
    for linea in ['Códigos: riesgo 0 SEGURO, 1 PRECAUCIÓN, 2 PELIGRO, 3 datos incompletos o calibrando.',
                  'GPS (gps_validation_state): 0 sin datos, 1 sin fix, 2 degradado, 3 válido, 4 vencido.',
                  'Calibración: 0 esperando, 1 reuniendo muestras, 2 referencia lista.',
                  'tiempo_s usa el reloj del Master desde el inicio de la captura. Las horas "hora_pc" son de la laptop.',
                  'Celdas vacías = dato no disponible (no se reemplaza por cero).']:
        ws.append([linea])
        ws.cell(row=ws.max_row, column=1).font = Font(italic=True, color='595959')
    ws.column_dimensions['A'].width = 52
    ws.column_dimensions['B'].width = 24
    ws.column_dimensions['C'].width = 60
    ws.column_dimensions['D'].width = 18
    for fila in ws.iter_rows(min_row=inicio_tabla + 1):
        fila[1].alignment = Alignment(horizontal='right')

    # ---------- Cambios de riesgo
    cambios, previo = [], None
    for f in diag:
        r = f.get('risk')
        if es_num(r) and r != previo:
            cambios.append({'tiempo_s': f.get('tiempo_s'), 'hora_pc': f.get('hora_pc'), 'utc': f.get('utc'),
                            'de': RIESGO.get(previo, '') if previo is not None else '(inicio)', 'a': RIESGO.get(r, r),
                            'speed_kmh': f.get('speed_kmh'), 'ltr_abs': f.get('ltr_abs'),
                            'ltr_dynamic': f.get('ltr_dynamic'), 'ltr_predicted': f.get('ltr_predicted'),
                            'roll_avg_deg': f.get('roll_avg_deg'), 'linea': f.get('linea')})
            previo = r
    ws_c = hoja_tabla('Cambios_riesgo', cambios, ['tiempo_s', 'hora_pc', 'utc', 'de', 'a', 'speed_kmh', 'ltr_abs',
                                                  'ltr_dynamic', 'ltr_predicted', 'roll_avg_deg', 'linea'],
                      'Cada vez que cambia el estado de riesgo calculado por el Master')
    nombres = {v: k for k, v in RIESGO.items()}
    for (celda,) in ws_c.iter_rows(min_row=2, min_col=5, max_col=5):
        if celda.value in nombres:
            celda.fill = PatternFill('solid', fgColor=COLOR_RIESGO[nombres[celda.value]])

    # ---------- Tablas de datos
    columnas_diag = ['tiempo_s', 'arranque', 'hora_pc', 'utc', 'riesgo', 'gps_estado'] + \
        [c for c in (diag[0].keys() if diag else []) if c not in ('tiempo_s', 'arranque', 'hora_pc', 'utc', 'riesgo', 'gps_estado')]
    ws_d = hoja_tabla('Diagnostico', diag, columnas_diag, 'Master: IMU frontal, GPS, agua, LTR y riesgo')
    columnas_t = ['tiempo_s', 'arranque', 'hora_pc', 'received_us', 'boot_id', 'sequence', 'perdidos', 'repetido',
                  'reinicio_slave', 'sent_us', 'orientation_us', 'acceleration_us', 'flags', 'roll_deg', 'pitch_deg',
                  'ax', 'ay', 'az', 'water_reading', 'legacy', 'linea']
    hoja_tabla('IMU_Trasera', trasera, columnas_t,
               'Paquetes del Slave recibidos por el Master. sent_us/orientation_us son del reloj del Slave')
    for f in cal:
        for lado in ('front', 'rear'):
            e = f.get(lado + '_state')
            f[lado + '_estado'] = CAL_ESTADO.get(e, '') if es_num(e) else ''
    columnas_cal = ['tiempo_s', 'arranque', 'hora_pc', 'front_estado', 'rear_estado'] + \
        [c for c in (cal[0].keys() if cal else []) if c not in ('tiempo_s', 'arranque', 'hora_pc', 'front_estado', 'rear_estado')]
    hoja_tabla('Calibracion', cal, columnas_cal, 'Calibración inicial (una línea por segundo)')
    ws_r = hoja_tabla('Recorrido', puntos, ['tramo', 'tiempo_s', 'utc', 'lat', 'lon', 'vel', 'dist', 'arranque', 'linea'],
                      f'Fixes GPS válidos distintos. Nuevo tramo si pasan más de {separacion_s:g} s, '
                      f'salto mayor a {max_kmh:g} km/h o reinicio')
    for fila in ws_r.iter_rows(min_row=2, min_col=4, max_col=5):
        for celda in fila:
            celda.number_format = '0.000000'
    hoja_tabla('Monitor', mon, ['tiempo_s', 'arranque', 'hora_pc', 'received_us', 'dropped', 'errors', 'linea'],
               'Contadores del monitor serial del Master')
    hoja_tabla('Mensajes', mensajes, ['linea', 'hora_pc', 'tipo', 'texto'],
               'Texto del puerto que no es @MASTER (avisos, reinicios) y líneas dañadas')
    wb['Mensajes'].column_dimensions['D'].width = 100

    # ---------- Gráficas (nativas de Excel, editables)
    wg = wb.create_sheet('Graficas', 1)
    wg['A1'] = 'Gráficas del ensayo'
    wg['A1'].font = titulo
    n = len(diag) + 1
    idx = {c: i + 1 for i, c in enumerate(columnas_diag)}

    def grafica(tit, eje_y, series, celda, hoja=ws_d, x_col='tiempo_s', filas=n, eje_x='Tiempo (s)', marcadores=False):
        ch = ScatterChart()
        ch.title, ch.style, ch.height, ch.width = tit, 13, 9, 26
        ch.x_axis.title, ch.y_axis.title = eje_x, eje_y
        ch.x_axis.delete = ch.y_axis.delete = False
        ch.display_blanks = 'gap'
        ch.legend.position = 'b'
        ch.x_axis.number_format = '0.0000' if marcadores else '0'
        ch.y_axis.number_format = '0.0000' if marcadores else 'General'
        ch.x_axis.majorGridlines = None
        ch.x_axis.crosses = ch.y_axis.crosses = 'min'  # ejes en el borde aunque haya negativos
        xs = Reference(hoja, min_col=x_col, min_row=2, max_row=filas)
        for color, (nombre, columna) in zip(COLORES, series):
            s = Series(Reference(hoja, min_col=columna, min_row=2, max_row=filas), xs, title=nombre)
            s.smooth = False
            if marcadores:
                s.marker.symbol, s.marker.size = 'circle', 4
                s.marker.graphicalProperties.solidFill = color
                s.marker.graphicalProperties.line.solidFill = color
            else:
                s.marker.symbol = 'none'
            s.graphicalProperties.line.solidFill = color
            s.graphicalProperties.line.width = 15000
            ch.series.append(s)
        wg.add_chart(ch, celda)

    if diag:
        grafica('Velocidad', 'km/h', [('utilizada por el Master', idx['speed_kmh']), ('GPS crudo', idx['gps_speed_kmh'])], 'A3',
                x_col=idx['tiempo_s'])
        grafica('LTR (umbrales: precaución 0.35, crítico ' + (f'{umbral:.2f}' if umbral else '0.80') + ')', 'LTR',
                [('LTR (pantalla)', idx['ltr_abs']), ('dinámico', idx['ltr_dynamic']), ('estático', idx['ltr_static']),
                 ('previsto', idx['ltr_predicted'])], 'A22', x_col=idx['tiempo_s'])
        grafica('Inclinación lateral (roll)', 'grados',
                [('frontal', idx['front_roll_deg']), ('trasera', idx['rear_roll_deg']),
                 ('promedio', idx['roll_avg_deg'])], 'A41', x_col=idx['tiempo_s'])
        grafica('Estado de riesgo (0 seguro, 1 precaución, 2 peligro, 3 incompleto)', 'código',
                [('riesgo', idx['risk'])], 'A60', x_col=idx['tiempo_s'])
    if puntos:
        grafica('Recorrido GPS', 'Latitud (°)', [('fixes GPS', 4)], 'R3', hoja=ws_r, x_col=5, filas=len(puntos) + 1,
                eje_x='Longitud (°)', marcadores=True)
    else:
        wg['R3'] = 'Sin fixes GPS válidos: no hay recorrido para graficar.'

    wb.move_sheet('Cambios_riesgo', offset=-(len(wb.sheetnames) - 3))
    wb.save(salida)
    return {'diagnostico': len(diag), 'imu_trasera': len(trasera), 'fixes': len(puntos), 'tramos_master': len(tramos)}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('carpeta', type=Path, help='Carpeta del ensayo creada por capturar_monitor_serial.py')
    parser.add_argument('--salida', type=Path, help='Archivo .xlsx (por defecto <carpeta>/analisis.xlsx)')
    parser.add_argument('--separacion-gps', type=float, default=3.0,
                        help='Segundos sin fix que cortan el recorrido en tramos (3)')
    parser.add_argument('--vel-max-recorrido', type=float, default=180.0,
                        help='Salto entre fixes, en km/h, que se considera error y corta el tramo (180)')
    parser.add_argument('--sobrescribir', action='store_true', help='Reemplazar un analisis.xlsx existente')
    args = parser.parse_args(argv)
    if not args.carpeta.is_dir():
        parser.error(f'No existe la carpeta {args.carpeta}')
    salida = args.salida or args.carpeta / 'analisis.xlsx'
    if salida.exists() and not args.sobrescribir:
        parser.error(f'{salida} ya existe. Use --sobrescribir o --salida otro.xlsx')
    if args.separacion_gps <= 0 or args.vel_max_recorrido <= 0:
        parser.error('Los límites del recorrido deben ser positivos.')
    try:
        datos = generar(args.carpeta, salida, args.separacion_gps, args.vel_max_recorrido)
    except PermissionError:
        raise SystemExit(f'No se pudo escribir {salida}. ¿Está abierto en Excel? Ciérrelo y repita.')
    print(f'Listo: {salida.resolve()}\n  {datos}')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
