"""Prepara registros SD por sesión, preservando ausencias y separando cortes GPS."""
from __future__ import annotations
import argparse, csv, hashlib, json, math, re
from pathlib import Path

TABLES = {
    'CALIBRACION': ('Calibracion', 'rear_rx_us,master_boot,master_us,tare_epoch,gps_state,rear_timestamped,rear_restart_hold,config_valid,front_stage,front_reason,front_last_reset_reason,front_samples,front_window_ms,front_resets,front_roll_zero_deg,front_pitch_zero_deg,rear_stage,rear_reason,rear_last_reset_reason,rear_samples,rear_window_ms,rear_resets,rear_roll_zero_deg,rear_pitch_zero_deg'.split(",")),
    'IMU_FRONTAL': ('IMU_Frontal', 'rear_rx_us,master_boot,master_us,sequence,rmc_utc,rmc_tijuana,utc_valid,front_sample_us,imu_flags,calibration,roll_deg,pitch_deg,yaw_deg,ax_ms2,ay_ms2,az_ms2,gx_rad_s,gy_rad_s,gz_rad_s'.split(",")),
    'IMU_TRASERA': ('IMU_Trasera', 'rear_read_us,orientation_read_us,acceleration_read_us,initialized,orientation_valid,acceleration_valid,updated_reports,roll_deg,pitch_deg,yaw_deg,ax_ms2,ay_ms2,az_ms2'.split(",")),
    'GPS': ('GPS', 'rear_rx_us,master_boot,master_us,sequence,rmc_utc,rmc_tijuana,utc_valid,validation_state,gps_flags,satellites,fix_quality,hdop,latitude_deg,longitude_deg,raw_speed_kmh,used_speed_kmh,rmc_received_us,gga_received_us,rmc_epoch_ms,gga_epoch_ms,rmc_age_ms,gga_age_ms,epoch_skew_ms,imu_stationary_ms'.split(",")),
    'AGUA': ('Agua', 'rear_read_us,last_valid_us,valid,simulated,relay_on,error,reading,last_valid_reading,fixed_full,assumed_pct'.split(",")),
    'RESULTADOS': ('Resultados', 'rear_rx_us,master_boot,master_us,sequence,rmc_utc,rmc_tijuana,utc_valid,legacy,risk,quality,result_flags,front_calibration,rear_calibration,speed_kmh,ltr_signed,ltr_abs,ltr_predicted,ay_effective_ms2,roll_avg_deg,pitch_avg_deg,water_pct,front_roll_deg,front_pitch_deg,rear_roll_deg,rear_pitch_deg,front_ay_ms2,rear_ay_ms2,ltr_static,ltr_dynamic,bank_deg,suspension_deg,pitch_ltr,predicted_pitch_ltr,max_safe_speed_kmh,min_turn_radius_m,critical_ltr_threshold,water_cm,water_gallons'.split(",")),
    'RADIO': ('Radio', 'rear_rx_us,master_boot,master_us,sequence,rmc_utc,rmc_tijuana,utc_valid,legacy,sequence_gap,duplicate_or_out_of_order,master_restarted'.split(",")),
    'SISTEMA': ('Sistema', 'rear_us,free_heap,minimum_heap,queue_used,queue_peak,dropped_master,dropped_rear,dropped_water,lost_io_records,mount_errors,write_errors,invalid_packets,foreign_packets,tx_success,tx_failure,tx_skipped'.split(",")),
    'EVENTO': ('Eventos', 'rear_rx_us,master_boot,master_us,sequence,event,gps_state,front_calibration,rear_calibration'.split(",")),
    'SESION': ('Sesion', 'schema,rear_boot,reset_reason,target,build'.split(",")),
}
NUMBER = re.compile(r'^[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?$')

def value(text):
    text = text.strip()
    if not text or text.lower() in {'nan', '-nan', 'inf', '-inf', 'infinity'}: return None
    if NUMBER.fullmatch(text):
        number = float(text)
        if not math.isfinite(number): return None
        return int(text) if re.fullmatch(r'[-+]?\d+', text) else number
    return text

def distance(a, b):
    p, q = math.radians(a['latitude_deg']), math.radians(b['latitude_deg'])
    dlat = q-p; dlon = math.radians(b['longitude_deg']-a['longitude_deg'])
    return 12742000 * math.asin(math.sqrt(min(1, math.sin(dlat/2)**2 + math.cos(p)*math.cos(q)*math.sin(dlon/2)**2)))

def route(rows, gap_seconds=3, max_kmh=180):
    points, seen, previous = [], set(), None
    segment, broken = 0, True
    for index, row in enumerate(rows):
        lat, lon = row.get('latitude_deg'), row.get('longitude_deg')
        flags = row.get('gps_flags')
        valid = (row.get('validation_state') == 3 and isinstance(flags, int) and flags & 6 == 6 and
                 isinstance(lat, (int, float)) and isinstance(lon, (int, float)) and
                 -90 <= lat <= 90 and -180 <= lon <= 180 and
                 isinstance(row.get('rmc_received_us'), (int, float)) and row['rmc_received_us'] > 0)
        if not valid: broken = True; continue
        key = (row.get('master_boot'), row['rmc_received_us'])
        if key in seen: continue
        seen.add(key)
        rx = row.get('rear_rx_us')
        if not isinstance(rx, (int, float)): broken = True; continue
        point = {k: row.get(k) for k in ('master_boot','rmc_utc','latitude_deg','longitude_deg','raw_speed_kmh')}
        point.update(source_row=index+6, rear_s=rx/1e6, rmc_us=row['rmc_received_us'])
        jump = False
        if previous:
            dt = point['rear_s'] - previous['rear_s']
            if point['master_boot'] == previous['master_boot'] and point['rmc_us'] < previous['rmc_us']:
                broken = True; continue
            jump = dt > 0 and distance(previous, point) / dt * 3.6 > max_kmh
            broken |= point['master_boot'] != previous['master_boot'] or dt <= 0 or dt > gap_seconds or jump
        if broken: segment += 1
        point.update(segment=segment, spatial_jump=jump)
        points.append(point); previous=point; broken=False
    return points

def prepare(source: Path, gap_seconds=3, max_kmh=180):
    source = Path(source)
    if source.is_dir():
        candidates = [p for p in source.iterdir() if p.is_file() and p.suffix.lower()=='.csv']
        if len(candidates) != 1:
            raise ValueError('La carpeta debe contener un único CSV; también puede indicar el archivo directamente.')
        path = candidates[0]
    else: path = source
    if not path.is_file(): raise ValueError('No se encontró el CSV. Indique el archivo o su carpeta de sesión.')
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    tables = {kind: dict(file=path.name, component=kind, sheet=sheet, present=True,
                         headers=keys, rows=[], sha256=digest)
              for kind,(sheet,keys) in TABLES.items()}
    warnings = []
    with path.open(encoding='utf-8-sig', newline='') as stream:
        def complete_lines():
            for number,line in enumerate(stream,1):
                if not line.endswith('\n'):
                    warnings.append(f'{path.name}, fila {number}: última fila sin terminar omitida')
                    break
                yield line
        reader = csv.DictReader(complete_lines())
        fields = reader.fieldnames or []
        if len(set(fields)) != len(fields): raise ValueError(f'{path.name}: encabezados repetidos')
        required = {'tipo','tiempo_us'} | {key for _,keys in TABLES.values() for key in keys}
        missing = required-set(fields)
        if missing: raise ValueError('El CSV no contiene las columnas requeridas: '+', '.join(sorted(missing)))
        for number,row in enumerate(reader,2):
            if None in row or any(item is None for item in row.values()):
                warnings.append(f'{path.name}, fila {number}: fila incompleta omitida'); continue
            kind = row['tipo']
            if kind not in tables:
                warnings.append(f'{path.name}, fila {number}: tipo desconocido {kind!r} omitido'); continue
            table = tables[kind]
            table['rows'].append({key: value(row[key]) for key in table['headers']})
    if not tables['SESION']['rows'] or any(row.get('schema') != 2 for row in tables['SESION']['rows']):
        raise ValueError('Falta la fila SESION con versión de formato 2.')
    points = route(tables['GPS']['rows'], gap_seconds, max_kmh)
    return dict(session=path.parent.name, tables=list(tables.values()), route=points, warnings=warnings,
                gap_seconds=gap_seconds, max_route_kmh=max_kmh,
                observed_distance_m=sum(distance(a,b) for a,b in zip(points,points[1:]) if a['segment']==b['segment']))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('session',type=Path);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--gap-seconds',type=float,default=3);parser.add_argument('--max-route-kmh',type=float,default=180)
    args=parser.parse_args()
    if args.gap_seconds<=0 or args.max_route_kmh<=0: parser.error('Los límites de ruta deben ser positivos.')
    data=prepare(args.session,args.gap_seconds,args.max_route_kmh)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(data,ensure_ascii=False,allow_nan=False),encoding='utf-8')
    print(f'{len(data["route"])} fixes GPS distintos. {len(data["warnings"])} avisos de importación.')
if __name__=='__main__':main()
