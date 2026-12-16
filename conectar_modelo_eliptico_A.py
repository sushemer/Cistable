#!/usr/bin/env python3
"""Cistable phase A: assumed volumetric fill and experimental LTR comparison.
Run after aplicar_modelo_eliptico.py. Only main.c is changed. No commit/push.
"""
import argparse
import math
from pathlib import Path
import subprocess
import sys

BRANCH = 'Jesus/Modelo-Elíptico'
PATH = Path('firmware/MasterEsp/main/main.c')

def git(*args):
    return subprocess.check_output(['git', *args], encoding='utf-8').strip()

def one(s, old, new):
    if s.count(old) != 1:
        raise ValueError('Expected exactly one anchor: ' + old[:100])
    return s.replace(old, new, 1)

def transform(s, fill, mass, bench):
    if 'ELLIPTICAL_PHASE_A' in s:
        raise ValueError('Phase A already applied; inspect git diff first.')
    if 'pendulum_simulate_elliptical_step' not in s or 'ELLIPTICAL EXP' not in s:
        raise ValueError('Apply the first elliptical script before phase A.')
    start = s.index('#define WATER_LEVEL_OVERRIDE 65')
    end = s.index('#endif', start) + len('#endif')
    s = s[:start] + f'''/* ELLIPTICAL_PHASE_A: configured volume, NOT a water sensor reading.
 * Dry mass below is an experimental assumption, not a verified vehicle mass.
 * Bench display option is NOT for driver safety or road deployment. */
#define ASSUMED_WATER_FILL_PERCENT {fill:.6f}f
#define EXPERIMENTAL_EMPTY_MASS_KG {mass:.6f}f
#define ELLIPTICAL_BENCH_ALERTS {int(bench)}
''' + s[end:]
    s = one(s, '#define PENDULUM_MAX_WATER_PERCENT 75.0f', '#define PENDULUM_MAX_WATER_PERCENT 95.0f')
    start = s.index('    const bool use_water_override = WATER_LEVEL_OVERRIDE >= 0;')
    end = s.index('    const float cg_height =', start)
    s = s[:start] + '''    /* Configured volumetric fill. No RS485 water reading required.
     * level is an equivalent height for legacy telemetry only. */
    const bool water_ok = true;
    const float tank_capacity_liters = water_liters(WATER_TANK_HEIGHT_CM);
    const float water_percent = ASSUMED_WATER_FILL_PERCENT;
    const float water_volume_liters = tank_capacity_liters * water_percent / 100.0f;
    float level_lo = 0.0f, level_hi = WATER_TANK_HEIGHT_CM;
    for (int i = 0; i < 24; ++i) {
        const float mid = 0.5f * (level_lo + level_hi);
        if (water_liters(mid) < water_volume_liters) level_lo = mid;
        else level_hi = mid;
    }
    const float level = water_percent >= 100.0f ? WATER_TANK_HEIGHT_CM :
        0.5f * (level_lo + level_hi);
''' + s[end:]
    s = one(s, 'water_percent < PENDULUM_MAX_WATER_PERCENT;', 'water_percent <= PENDULUM_MAX_WATER_PERCENT;')
    s = one(s, '    const float slosh_ay = 0.0f;', '''    const float slosh_ay = 0.0f; /* Legacy static path, unchanged. */
    bool elliptical_ltr_valid = false;
    float elliptical_effective_ay = 0.0f;
    float elliptical_delta_ay = 0.0f;
    float circular_effective_ay = 0.0f;
    bool circular_reference_valid = false;
    float reference_effective_ay = 0.0f;
    static pendulum_state_t circular_reference = {0};''')
    s = one(s, '            s_water_pendulum_state = (pendulum_state_t){0};\n            s_long_pendulum_state', '            s_water_pendulum_state = (pendulum_state_t){0};\n            circular_reference = (pendulum_state_t){0};\n            s_long_pendulum_state')
    s = one(s, '         * Do not feed these uncalibrated results into driver alerts. */', '         * Compare experimental LTRs; optional bench-only display below. */')
    s = one(s, '                ESP_LOGW(TAG,"Experimental elliptical step invalid");', '                circular_reference = (pendulum_state_t){0};\n                ESP_LOGW(TAG,"Experimental elliptical step invalid");')
    start = s.index('                /* Keep experimental state separate from static risk:')
    end = s.index('                static int64_t last_elliptical_log_us;', start)
    s = s[:start] + '''                /* Alternative A: acceleration correction, weighted once.
                 * The paired comparisons use tank-frame specific force;
                 * no second gravity or roll projection in ltr_calculate.
                 * This is an approximate LTR, not the component moment model. */
                const float total_mass = EXPERIMENTAL_EMPTY_MASS_KG + water_mass_kg;
                const float fraction = trammel.mp_kg / total_mass;
                reference_effective_ay = motion.specific_force_y_m_s2;
                elliptical_delta_ay = fraction *
                    s_water_pendulum_state.acceleration_y_bob_m_s2;
                elliptical_effective_ay = reference_effective_ay + elliptical_delta_ay;
                elliptical_ltr_valid = isfinite(elliptical_effective_ay) &&
                    isfinite(fraction) && fraction >= 0.0f && fraction <= 1.0f;
                /* Circular comparison uses same forcing, moving mass, damping
                 * and vertical semiaxis as radius. Not the exact old firmware. */
                pendulum_model_t circular_model = model;
                circular_model.gravity_m_s2 = -motion.specific_force_z_m_s2;
                const float inertia = model.mass_kg * trammel.bp_m * trammel.bp_m;
                float circular_ay = 0.0f;
                circular_reference_valid = pendulum_simulate_vehicle_step(
                    &circular_model, &circular_reference, inertia, 0.0f,
                    reference_effective_ay, dt_s) && pendulum_lateral_acceleration(
                    &circular_model, &circular_reference, inertia, 0.0f,
                    reference_effective_ay, &circular_ay);
                circular_effective_ay = reference_effective_ay + fraction * circular_ay;
                circular_reference_valid = circular_reference_valid && isfinite(circular_effective_ay);
                if (!circular_reference_valid) circular_reference = (pendulum_state_t){0};
''' + s[end:]
    s = one(s, '        } else {\n            s_water_pendulum_state=(pendulum_state_t){0};\n        }', '        } else {\n            s_water_pendulum_state=(pendulum_state_t){0};\n            circular_reference=(pendulum_state_t){0};\n        }')
    s = one(s, '    } else {\n        s_water_pendulum_state = (pendulum_state_t){0};\n        s_long_pendulum_state', '    } else {\n        s_water_pendulum_state = (pendulum_state_t){0};\n        circular_reference = (pendulum_state_t){0};\n        s_long_pendulum_state')
    # The expanded transverse range must not expand the old pitch model.
    s = one(s, '        if (water_mass_kg > 0.0f) {\n            const pendulum_model_t long_model', '        if (water_mass_kg > 0.0f && water_percent < 75.0f) {\n            const pendulum_model_t long_model')
    s = one(s, '    float max_safe_ay_warn = 0.0f;', '''    /* Shadow comparison: same CG, track and effective acceleration convention.
     * roll=0 because gravity/tilt is already included in specific force. */
    ltr_result_t ellipse_ltr = {0}, circle_ltr = {0}, reference_ltr = {0};
    if (elliptical_ltr_valid) {
        elliptical_ltr_valid = ltr_calculate(&ltr_config, 0.0f,
            elliptical_effective_ay, &ellipse_ltr);
    }
    if (circular_reference_valid) {
        circular_reference_valid = ltr_calculate(&ltr_config, 0.0f,
            circular_effective_ay, &circle_ltr);
    }
    const bool reference_valid = elliptical_ltr_valid &&
        ltr_calculate(&ltr_config, 0.0f, reference_effective_ay, &reference_ltr);
    static int64_t last_ltr_comparison_us;
    if (now_us - last_ltr_comparison_us >= 500000LL) {
        ESP_LOGI(TAG, "LTR EXP fill_assumed=%.1f dry_mass_assumed=%.1f active=%d valid=%d legacy=%.4f reference=%.4f circular=%.4f elliptical=%.4f delta_ay=%.4f test_warn=%d test_critical=%d",
            water_percent, EXPERIMENTAL_EMPTY_MASS_KG, (int)pendulum_active,
            (int)elliptical_ltr_valid, ltr,
            reference_valid ? reference_ltr.raw_value : NAN,
            circular_reference_valid ? circle_ltr.raw_value : NAN,
            elliptical_ltr_valid ? ellipse_ltr.raw_value : NAN,
            elliptical_ltr_valid ? elliptical_delta_ay : NAN,
            (int)(elliptical_ltr_valid && fabsf(ellipse_ltr.raw_value) >= STATIC_RISK_LTR_THRESHOLD),
            (int)(elliptical_ltr_valid && fabsf(ellipse_ltr.raw_value) >= CRITICAL_LTR_THRESHOLD));
        last_ltr_comparison_us = now_us;
    }
    /* Explicit bench-only option: preserve any higher legacy magnitude.
     * Invalid experimental data never replaces the legacy result. */
#if ELLIPTICAL_BENCH_ALERTS
    if (elliptical_ltr_valid && fabsf(ellipse_ltr.value) > fabsf(ltr))
        ltr = ellipse_ltr.value;
#endif

    float max_safe_ay_warn = 0.0f;''')
    return s

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--dry-run',action='store_true')
    p.add_argument('--fill',type=float,default=90.0,help='assumed volume percent: 90 to 100; above 95 disables slosh')
    p.add_argument('--empty-mass-kg',type=float,default=5443.0,help='experimental dry mass assumption, not verified')
    p.add_argument('--bench-alerts',action='store_true',help='enable experimental LTR in legacy display only for stationary bench tests; never road deployment')
    a=p.parse_args()
    if not math.isfinite(a.fill) or not 90 <= a.fill <= 100: raise ValueError('Fill must be 90 to 100 percent')
    if not math.isfinite(a.empty_mass_kg) or a.empty_mass_kg <= 0 or a.empty_mass_kg > 100000: raise ValueError('Invalid assumed empty mass')
    root=Path(git('rev-parse','--show-toplevel'))
    if git('branch','--show-current')!=BRANCH: raise ValueError('Switch to '+BRANCH)
    target=root/PATH
    original=target.read_bytes()
    text=original.decode('utf-8').replace('\r\n','\n')
    new=transform(text,a.fill,a.empty_mass_kg,a.bench_alerts)
    if not a.dry_run:
        if target.read_bytes()!=original: raise ValueError('main.c changed during operation')
        # Backup outside tracked source tree, then atomic replacement.
        backup=root/'.git'/'cistable_phase_a_main_backup.c'
        if backup.exists(): raise ValueError('Phase A backup already exists: '+str(backup))
        backup.write_bytes(original)
        tmp=target.with_name('main.c.phase_a.tmp')
        try:
            tmp.write_bytes(new.replace('\n','\r\n' if b'\r\n' in original else '\n').encode('utf-8'))
            tmp.replace(target)
        finally:
            if tmp.exists(): tmp.unlink()
        print('Backup:',backup)
    print('DRY RUN OK' if a.dry_run else 'Applied (not committed)')
    print('Only modified:',PATH)
    print(f'Assumed fill={a.fill:g}% ; assumed dry mass={a.empty_mass_kg:g} kg')
    print('Bench display enabled - stationary tests only' if a.bench_alerts else 'Shadow LTR comparison only; legacy alerts retained')
    if a.fill>95: print('Slosh disabled above empirical range; experimental LTR invalid by design.')
    print('No sensor measurement, ESP-IDF build or road validation performed.')

if __name__=='__main__':
    try: main()
    except (ValueError,OSError,subprocess.CalledProcessError) as e: sys.exit('ERROR: '+str(e))
