#!/usr/bin/env python3
"""Apply experimental Cistable transverse model on Jesus/Modelo-Elíptico.
Run from anywhere inside the repository. No commit/push. Requires a clean tree.
"""
import argparse
from pathlib import Path
import subprocess
import shutil
import tempfile
import sys

BRANCH = 'Jesus/Modelo-Elíptico'
BASE = Path('firmware/MasterEsp/main')

def git(*args):
    return subprocess.check_output(['git', *args], text=True, encoding='utf-8').strip()

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Expected exactly one anchor: '+old[:120])
    return text.replace(old,new,1)

PENDULUM_HEADER = r'''
/* Transverse equivalent mass model: y right, z down, theta=0 at bottom. */
typedef struct {
    float bp_m, ap_m, mp_kg, mf_kg, bf_m, omega_n_rad_s;
    bool is_valid;
} trammel_params_t;

/* Positive roll rotates down toward +y. Specific force = a - g,
 * at tank center, expressed in tank axes. Inputs must be calibrated. */
typedef struct {
    float roll_rate_rad_s, roll_accel_rad_s2;
    float specific_force_y_m_s2, specific_force_z_m_s2;
} pendulum_tank_motion_t;

bool pendulum_compute_trammel_params(float fill_ratio, float semi_axis_a_m,
    float semi_axis_b_m, float liquid_mass_kg, trammel_params_t *out);
bool pendulum_elliptical_angular_acceleration(const pendulum_model_t *model,
    const pendulum_state_t *state, const trammel_params_t *trammel,
    const pendulum_tank_motion_t *motion, float *alpha);
bool pendulum_elliptical_update_kinematics(pendulum_state_t *state,
    const trammel_params_t *trammel, const pendulum_tank_motion_t *motion);
bool pendulum_simulate_elliptical_step(const pendulum_model_t *model,
    pendulum_state_t *state, const trammel_params_t *trammel,
    const pendulum_tank_motion_t *motion, float dt_s);
'''
PENDULUM_CODE = r'''
/* Transverse empirical coefficients carried over from VF. The fixed mass
 * position conserves the centroid of a level ideal elliptical cylinder. */
bool pendulum_compute_trammel_params(float d, float a, float b,
                                     float mass, trammel_params_t *out)
{
    if (!out) return false;
    *out = (trammel_params_t){0};
    if (!isfinite(d) || d < 0.05f || d > 0.95f ||
        !valid_positive(a) || !valid_positive(b) || !valid_positive(mass))
        return false;
    const float l = a / b, l2 = l*l, d2 = d*d, d3 = d2*d;
    if (l < 0.5f || l > 2.5f) return false;
    const float bp = b*(1.089f + 0.726f*d - 0.1379f*l
        - 0.953f*d2 - 1.216f*l*d + 0.05141f*l2
        - 0.06107f*d3 + 0.5739f*l*d2 + 0.1632f*l2*d);
    const float ap = bp*l;
    const float mp = mass*(0.7844f - 1.729f*d + 0.3351f*l
        + 1.156f*d2 + 0.7256f*l*d - 0.1254f*l2
        - 0.3219f*d3 - 0.9152f*l*d2 + 0.08043f*l2*d);
    const float mf = mass - mp;
    if (!valid_positive(bp) || !valid_positive(ap) ||
        !valid_positive(mp) || !valid_positive(mf)) return false;
    /* Solve the filled segment area for normalized free-surface height u.
     * u is positive upward, while the modeled z coordinate is downward. */
    float lo=-1.0f, hi=1.0f;
    for (int i=0; i<24; ++i) {
        const float u=(lo+hi)*0.5f;
        const float f=(asinf(u)+PENDULUM_PI*0.5f+
            u*sqrtf(fmaxf(0.0f,1.0f-u*u)))/PENDULUM_PI;
        if (f<d) lo=u; else hi=u;
    }
    const float u=(lo+hi)*0.5f;
    const float zcg=2.0f*b*powf(fmaxf(0.0f,1.0f-u*u),1.5f)/
        (3.0f*PENDULUM_PI*d);
    const float bf=(mass*zcg-mp*bp)/mf;
    const float wn=sqrtf(9.80665f*bp/(ap*ap));
    if (!isfinite(bf) || !valid_positive(wn)) return false;
    *out=(trammel_params_t){.ap_m=ap,.bp_m=bp,.mp_kg=mp,.mf_kg=mf,
        .bf_m=bf,.omega_n_rad_s=wn,.is_valid=true};
    return true;
}

static bool elliptical_inputs_valid(const pendulum_state_t *s,
    const trammel_params_t *t, const pendulum_tank_motion_t *m)
{
    return s && t && m && t->is_valid &&
        valid_positive(t->ap_m) && valid_positive(t->bp_m) &&
        isfinite(s->angle_rad) && isfinite(s->angular_rate_rad_s) &&
        isfinite(m->roll_rate_rad_s) && isfinite(m->roll_accel_rad_s2) &&
        isfinite(m->specific_force_y_m_s2) &&
        isfinite(m->specific_force_z_m_s2);
}

bool pendulum_elliptical_angular_acceleration(const pendulum_model_t *model,
    const pendulum_state_t *state, const trammel_params_t *t,
    const pendulum_tank_motion_t *m, float *alpha)
{
    if (!alpha || !model || !elliptical_inputs_valid(state,t,m) ||
        !isfinite(model->damping_coefficient) ||
        model->damping_coefficient < 0.0f) return false;
    const float a=t->ap_m,b=t->bp_m;
    const float s=sinf(state->angle_rad), k=cosf(state->angle_rad);
    const float w=state->angular_rate_rad_s,q=m->roll_rate_rad_s;
    const float D=a*a*k*k+b*b*s*s;
    if (!valid_positive(D)) return false;
    /* Tangential projection of specific force and rotating-frame terms.
     * Coriolis is perpendicular to the relative velocity, hence absent here. */
    const float result=(-a*m->specific_force_y_m_s2*k+
        b*m->specific_force_z_m_s2*s+
        (a*a-b*b)*s*k*(w*w+q*q)-
        a*b*m->roll_accel_rad_s2)/D-model->damping_coefficient*w;
    if (!isfinite(result)) return false;
    *alpha=result;
    return true;
}

bool pendulum_elliptical_update_kinematics(pendulum_state_t *state,
    const trammel_params_t *t, const pendulum_tank_motion_t *m)
{
    if (!elliptical_inputs_valid(state,t,m) ||
        !isfinite(state->angular_acceleration_rad_s2)) return false;
    const float a=t->ap_m,b=t->bp_m;
    const float s=sinf(state->angle_rad), k=cosf(state->angle_rad);
    const float w=state->angular_rate_rad_s, alpha=state->angular_acceleration_rad_s2;
    const float q=m->roll_rate_rad_s, dq=m->roll_accel_rad_s2;
    const float y=a*s,z=b*k,vy=a*k*w,vz=-b*s*w;
    /* Includes relative, Coriolis, Euler and centripetal acceleration. */
    const float ay=a*(alpha*k-w*w*s)+2.0f*q*vz+dq*z-q*q*y;
    const float az=-b*(alpha*s+w*w*k)-2.0f*q*vy-dq*y-q*q*z;
    if (!isfinite(y)||!isfinite(z)||!isfinite(vy)||!isfinite(vz)||
        !isfinite(ay)||!isfinite(az)) return false;
    state->position_y_m=y; state->position_z_m=z;
    state->velocity_y_m_s=vy; state->velocity_z_m_s=vz;
    state->acceleration_y_bob_m_s2=ay;
    state->acceleration_z_bob_m_s2=az;
    return true;
}

bool pendulum_simulate_elliptical_step(const pendulum_model_t *model,
    pendulum_state_t *state, const trammel_params_t *t,
    const pendulum_tank_motion_t *m, float dt_s)
{
    if (!state || !valid_positive(dt_s) || dt_s>0.02f) return false;
    pendulum_state_t next=*state;
    float alpha;
    if (!pendulum_elliptical_angular_acceleration(model,&next,t,m,&alpha))
        return false;
    /* Semi-implicit Euler; evaluate alpha again at the new state. */
    next.angular_rate_rad_s+=alpha*dt_s;
    next.angle_rad+=next.angular_rate_rad_s*dt_s;
    if (!pendulum_elliptical_angular_acceleration(model,&next,t,m,
        &next.angular_acceleration_rad_s2) ||
        !pendulum_elliptical_update_kinematics(&next,t,m)) return false;
    *state=next;
    return true;
}
'''
LTR_HEADER = r'''
/* Road frame: y right, z down; heights above road, lateral positions
 * from track midpoint. Specific force is acceleration minus gravity. */
typedef struct {
    float mass_kg, lateral_position_m, height_m;
    float specific_force_y_m_s2, specific_force_z_m_s2;
} ltr_mass_component_t;

/* rigid_roll_moment_Nm is the signed rotational inertia correction,
 * already expressed with the LTR sign convention (left minus right).
 * raw_value preserves the unclamped result. Roll metadata is not inferred. */
bool ltr_calculate_from_components(const ltr_config_t *config,
    const ltr_mass_component_t *components, size_t component_count,
    float rigid_roll_moment_Nm, ltr_result_t *result);
'''
LTR_CODE = r'''
bool ltr_calculate_from_components(const ltr_config_t *config,
    const ltr_mass_component_t *components, size_t count,
    float rigid_roll_moment_Nm, ltr_result_t *result)
{
    if (!result) return false;
    *result=(ltr_result_t){0};
    if (!config || !components || !count ||
        !isfinite(config->track_width_m) || config->track_width_m<=0 ||
        !isfinite(config->minimum_value) || !isfinite(config->maximum_value) ||
        config->minimum_value>config->maximum_value ||
        !isfinite(rigid_roll_moment_Nm)) return false;
    float normal=0, lateral=0, mass=0, moment=rigid_roll_moment_Nm;
    for (size_t i=0;i<count;++i) {
        const ltr_mass_component_t *p=&components[i];
        if (!isfinite(p->mass_kg)||p->mass_kg<0 ||
            !isfinite(p->height_m)||!isfinite(p->lateral_position_m)||
            !isfinite(p->specific_force_y_m_s2)||
            !isfinite(p->specific_force_z_m_s2)) return false;
        const float fy=p->mass_kg*p->specific_force_y_m_s2;
        const float n=-p->mass_kg*p->specific_force_z_m_s2;
        normal+=n; lateral+=fy; mass+=p->mass_kg;
        moment+=p->height_m*fy-p->lateral_position_m*n;
    }
    if (!isfinite(normal)||normal<=0||!isfinite(mass)||mass<=0||
        !isfinite(lateral)||!isfinite(moment)) return false;
    const float denominator=config->track_width_m*normal;
    if (!isfinite(denominator)||denominator<=0) return false;
    const float raw=2.0f*moment/denominator;
    const float effective=lateral/mass;
    if (!isfinite(raw)||!isfinite(effective)) return false;
    result->valid=true;
    result->roll_deg=NAN;
    result->lateral_accel_m_s2=NAN;
    result->effective_lateral_accel_m_s2=effective;
    result->raw_value=raw;
    result->value=fminf(fmaxf(raw,config->minimum_value),config->maximum_value);
    return true;
}
'''
MAIN_BLOCK = r'''        /* Experimental transverse model. The rear packet lacks gyro and
         * vertical acceleration. Use the rear roll/ay pair with zero roll
         * rate/acceleration and vertical linear acceleration provisionally.
         * Do not feed these uncalibrated results into driver alerts. */
        trammel_params_t trammel={0};
        const bool trammel_ok=pendulum_compute_trammel_params(
            water_percent/100.0f, WATER_TANK_WIDTH_CM/200.0f,
            WATER_TANK_HEIGHT_CM/200.0f, water_mass_kg, &trammel);
        if (trammel_ok && remote_ok) {
            const float phi=rear_roll*DEG_TO_RAD;
            const pendulum_tank_motion_t motion={
                .roll_rate_rad_s=0.0f,
                .roll_accel_rad_s2=0.0f,
                /* Provisional: rear ay is body-frame linear acceleration
                 * with the model's lateral sign, at the tank origin. */
                .specific_force_y_m_s2=rear_ay+GRAVITY_M_S2*sinf(phi),
                .specific_force_z_m_s2=-GRAVITY_M_S2*cosf(phi),
            };
            const pendulum_model_t model={
                .mass_kg=trammel.mp_kg,
                .pivot_to_cg_m=trammel.bp_m,
                .gravity_m_s2=GRAVITY_M_S2,
                .damping_coefficient=2.0f*0.07f*trammel.omega_n_rad_s,
            };
            if (!pendulum_simulate_elliptical_step(&model,
                &s_water_pendulum_state,&trammel,&motion,dt_s)) {
                s_water_pendulum_state=(pendulum_state_t){0};
                ESP_LOGW(TAG,"Experimental elliptical step invalid");
            } else {
                /* Keep experimental state separate from static risk:
                 * gross/empty mass and tank height are not verified. */
                static int64_t last_elliptical_log_us;
                if (now_us-last_elliptical_log_us>=500000LL) {
                    ESP_LOGI(TAG,"ELLIPTICAL EXP theta=%.4f omega=%.4f alpha=%.4f y=%.4f z=%.4f ay=%.4f az=%.4f",
                        s_water_pendulum_state.angle_rad,
                        s_water_pendulum_state.angular_rate_rad_s,
                        s_water_pendulum_state.angular_acceleration_rad_s2,
                        s_water_pendulum_state.position_y_m,
                        s_water_pendulum_state.position_z_m,
                        s_water_pendulum_state.acceleration_y_bob_m_s2,
                        s_water_pendulum_state.acceleration_z_bob_m_s2);
                    last_elliptical_log_us=now_us;
                }
            }
        } else {
            s_water_pendulum_state=(pendulum_state_t){0};
        }
        if (water_mass_kg > 0.0f) {
'''
TEST_CODE = r'''
#include "pendulum_module.h"
#include "ltr_module.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static void near(float a,float b,float tol){assert(fabsf(a-b)<tol);}
int main(void){
    const float g=9.80665f;
    pendulum_model_t p={.gravity_m_s2=g,.mass_kg=1,.pivot_to_cg_m=.5f};
    trammel_params_t t={.ap_m=.612f,.bp_m=.345f,.is_valid=true};
    pendulum_tank_motion_t m={.specific_force_z_m_s2=-g};
    pendulum_state_t s={0}; float alpha;
    assert(pendulum_elliptical_angular_acceleration(&p,&s,&t,&m,&alpha));
    near(alpha,0,1e-6f);
    m.specific_force_y_m_s2=2;
    assert(pendulum_elliptical_angular_acceleration(&p,&s,&t,&m,&alpha));
    near(alpha,-2/.612f,1e-5f);
    t.ap_m=t.bp_m=.5f; s.angle_rad=.3f;s.angular_rate_rad_s=.7f;
    m.roll_rate_rad_s=.4f;m.roll_accel_rad_s2=.2f;p.damping_coefficient=.1f;
    assert(pendulum_elliptical_angular_acceleration(&p,&s,&t,&m,&alpha));
    near(alpha,(-2*cosf(.3f)-g*sinf(.3f))/.5f-.2f-.07f,1e-5f);
    t.ap_m=.612f;t.bp_m=.345f;m=(pendulum_tank_motion_t){.specific_force_z_m_s2=-g};
    p.damping_coefficient=0;s=(pendulum_state_t){.angle_rad=.01f};
    float elapsed=0,first=0,period=0;int crossings=0;
    for(int i=0;i<5000;i++){
        float prev=s.angle_rad;
        assert(pendulum_simulate_elliptical_step(&p,&s,&t,&m,.001f));elapsed+=.001f;
        near(s.position_y_m*s.position_y_m/(t.ap_m*t.ap_m)+s.position_z_m*s.position_z_m/(t.bp_m*t.bp_m),1,1e-5f);
        if(prev>0&&s.angle_rad<=0){if(crossings++==0)first=elapsed;else{period=elapsed-first;break;}}
    }
    near(period,2*3.14159265f*sqrtf(.612f*.612f/(g*.345f)),.01f);
    assert(!pendulum_simulate_elliptical_step(&p,&s,&t,&m,0));
    assert(pendulum_compute_trammel_params(.5f,1.1f,.62f,3000,&t));
    near(t.mp_kg+t.mf_kg,3000,.001f);
    near((t.mp_kg*t.bp_m+t.mf_kg*t.bf_m)/3000,4*.62f/(3*3.14159265f),1e-5f);
    ltr_config_t cfg={.track_width_m=1.6f,.minimum_value=-1,.maximum_value=1};
    ltr_mass_component_t a={.mass_kg=100,.height_m=1.2f,.specific_force_z_m_s2=-g,.specific_force_y_m_s2=2};
    ltr_result_t r;
    assert(ltr_calculate_from_components(&cfg,&a,1,0,&r));near(r.raw_value,2*1.2f*2/(1.6f*g),1e-5f);
    a.specific_force_y_m_s2=0;a.lateral_position_m=.2f;
    assert(ltr_calculate_from_components(&cfg,&a,1,0,&r));near(r.raw_value,-.25f,1e-6f);
    a.specific_force_z_m_s2=0;assert(!ltr_calculate_from_components(&cfg,&a,1,0,&r));
    printf("Host checks OK; small-angle period %.3f s\n",period);
    return 0;
}
'''

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dry-run',action='store_true')
    parser.add_argument('--test',action='store_true',help='Compile host tests with gcc before changing files')
    args=parser.parse_args()
    root=Path(git('rev-parse','--show-toplevel'))
    if git('branch','--show-current')!=BRANCH: raise ValueError('Switch to '+BRANCH+' first')
    # Refuse tracked changes; the downloaded script may be an untracked file.
    if git('status','--porcelain','--untracked-files=no'): raise ValueError('Commit or stash tracked changes first')
    paths=[BASE/'modules/pendulum/pendulum_module.h',BASE/'modules/pendulum/pendulum_module.c',BASE/'modules/ltr/ltr_module.h',BASE/'modules/ltr/ltr_module.c',BASE/'main.c']
    orig=[(root/p).read_text(encoding='utf-8') for p in paths]
    h,c,lh,lc,m=orig
    if 'pendulum_simulate_elliptical_step' in h or 'ltr_calculate_from_components' in lh: raise ValueError('Already applied or incompatible source')
    h=replace_once(h,'    float angular_rate_rad_s;\n} pendulum_state_t;', '''    float angular_rate_rad_s;
    float angular_acceleration_rad_s2;
    float position_y_m, position_z_m;
    float velocity_y_m_s, velocity_z_m_s;
    /* Inertial acceleration minus origin acceleration, in tank axes. */
    float acceleration_y_bob_m_s2, acceleration_z_bob_m_s2;
} pendulum_state_t;''')+PENDULUM_HEADER
    c=replace_once(c,'#include <math.h>','#include <math.h>\n#include <stddef.h>')+PENDULUM_CODE
    lh=replace_once(lh,'#include <stdbool.h>','#include <stdbool.h>\n#include <stddef.h>')+LTR_HEADER
    lc=lc+LTR_CODE
    start=m.index('        const pendulum_model_t model = {',m.index('static void calculate_telemetry'))
    end=m.index('            const pendulum_model_t long_model',start)
    assert 'pendulum_simulate_vehicle_step' in m[start:end] and 'pendulum_lateral_acceleration' in m[start:end]
    m=m[:start]+MAIN_BLOCK+m[end:]
    m=replace_once(m,'            effective_cg_height += water_percent / 100.0f * PENDULUM_LENGTH_M *\n                                   fabsf(sinf(s_water_pendulum_state.angle_rad));','            /* Static CG estimate retained until measured mass geometry is available. */')
    m=replace_once(m,'    float slosh_ay = 0.0f;','    /* No unvalidated dynamic contribution to static risk. */\n    const float slosh_ay = 0.0f;')
    modified=[h,c,lh,lc,m]
    if args.test:
        gcc=shutil.which('gcc')
        if not gcc: raise ValueError('gcc not found; use --dry-run or run without --test, then idf.py build')
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp)
            for path,content in zip(paths[:4],modified[:4]): (t/path.name).write_text(content,encoding='utf-8')
            (t/'test.c').write_text(TEST_CODE,encoding='utf-8')
            subprocess.run([gcc,'-std=c99','-Wall','-Wextra','-Werror','-I',tmp,str(t/'test.c'),str(t/'pendulum_module.c'),str(t/'ltr_module.c'),'-lm','-o',str(t/'test.exe')],check=True)
            subprocess.run([str(t/'test.exe')],check=True)
    if not args.dry_run:
        written=[]
        try:
            for p,data,previous in zip(paths,modified,orig):
                target=root/p
                if target.read_text(encoding='utf-8')!=previous: raise ValueError('File changed during operation: '+str(p))
                written.append((target,previous))
                target.write_text(data,encoding='utf-8')
        except Exception:
            for target,previous in written: target.write_text(previous,encoding='utf-8')
            raise
    print(('DRY RUN OK' if args.dry_run else 'Applied (not committed)')+':')
    for p in paths: print('  '+str(p))
    print('Experimental logs only; static LTR retained. No full dynamic LTR or live roll inputs yet.')

if __name__=='__main__':
    try: main()
    except (ValueError,AssertionError, OSError,subprocess.CalledProcessError) as e:
        sys.exit('ERROR: '+str(e))
