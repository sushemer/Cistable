#include "pendulum_module.h"

#include <math.h>
#include <stddef.h>

#define PENDULUM_PI 3.14159265358979323846f

static bool valid_positive(float value)
{
    return isfinite(value) && value > 0.0f;
}

bool pendulum_estimate_inertia(const pendulum_measurement_t *measurement,
                               pendulum_inertia_result_t *result)
{
    if (result == NULL) return false;
    *result = (pendulum_inertia_result_t){0};
    if (measurement == NULL || !valid_positive(measurement->mass_kg) ||
        !valid_positive(measurement->pivot_to_cg_m) ||
        !valid_positive(measurement->gravity_m_s2) ||
        !valid_positive(measurement->period_s)) return false;

    const float omega = 2.0f * PENDULUM_PI / measurement->period_s;
    const float inertia_pivot = measurement->mass_kg * measurement->gravity_m_s2 *
                                measurement->pivot_to_cg_m / (omega * omega);
    const float inertia_cg = inertia_pivot - measurement->mass_kg *
                             measurement->pivot_to_cg_m * measurement->pivot_to_cg_m;
    if (!isfinite(inertia_pivot) || !isfinite(inertia_cg) || inertia_cg < 0.0f) return false;

    result->valid = true;
    result->inertia_about_pivot_kg_m2 = inertia_pivot;
    result->inertia_about_cg_kg_m2 = inertia_cg;
    result->angular_frequency_rad_s = omega;
    return true;
}

bool pendulum_simulate_step(const pendulum_model_t *model,
                            pendulum_state_t *state,
                            float inertia_about_pivot_kg_m2,
                            float dt_s)
{
    return pendulum_simulate_vehicle_step(model, state, inertia_about_pivot_kg_m2,
                                          0.0f, 0.0f, dt_s);
}

bool pendulum_simulate_vehicle_step(const pendulum_model_t *model,
                                    pendulum_state_t *state,
                                    float inertia_about_pivot_kg_m2,
                                    float chassis_roll_rad,
                                    float lateral_accel_m_s2,
                                    float dt_s)
{
    if (model == NULL || state == NULL || !valid_positive(model->mass_kg) ||
        !valid_positive(model->pivot_to_cg_m) || !valid_positive(model->gravity_m_s2) ||
        !valid_positive(inertia_about_pivot_kg_m2) || !valid_positive(dt_s) ||
        !isfinite(model->damping_coefficient) || !isfinite(chassis_roll_rad) ||
        !isfinite(lateral_accel_m_s2) || !isfinite(state->angle_rad) ||
        !isfinite(state->angular_rate_rad_s)) return false;

    const float absolute_angle_rad = state->angle_rad + chassis_roll_rad;
    const float angular_acceleration =
        -(model->mass_kg * model->pivot_to_cg_m / inertia_about_pivot_kg_m2) *
            (model->gravity_m_s2 * sinf(absolute_angle_rad) +
             lateral_accel_m_s2 * cosf(absolute_angle_rad)) -
        model->damping_coefficient * state->angular_rate_rad_s;
    state->angular_rate_rad_s += angular_acceleration * dt_s;
    state->angle_rad += state->angular_rate_rad_s * dt_s;
    return isfinite(state->angle_rad) && isfinite(state->angular_rate_rad_s);
}

bool pendulum_lateral_acceleration(const pendulum_model_t *model,
                                   const pendulum_state_t *state,
                                   float inertia_about_pivot_kg_m2,
                                   float chassis_roll_rad,
                                   float lateral_accel_m_s2,
                                   float *acceleration_m_s2)
{
    if (acceleration_m_s2 == NULL) return false;
    *acceleration_m_s2 = 0.0f;
    if (model == NULL || state == NULL || !valid_positive(model->mass_kg) ||
        !valid_positive(model->pivot_to_cg_m) || !valid_positive(model->gravity_m_s2) ||
        !valid_positive(inertia_about_pivot_kg_m2) ||
        !isfinite(model->damping_coefficient) || !isfinite(chassis_roll_rad) ||
        !isfinite(lateral_accel_m_s2) || !isfinite(state->angle_rad) ||
        !isfinite(state->angular_rate_rad_s)) {
        return false;
    }

    const float absolute_angle_rad = state->angle_rad + chassis_roll_rad;
    const float angular_acceleration =
        -(model->mass_kg * model->pivot_to_cg_m / inertia_about_pivot_kg_m2) *
            (model->gravity_m_s2 * sinf(absolute_angle_rad) +
             lateral_accel_m_s2 * cosf(absolute_angle_rad)) -
        model->damping_coefficient * state->angular_rate_rad_s;
    *acceleration_m_s2 = model->pivot_to_cg_m *
        (angular_acceleration * cosf(absolute_angle_rad) -
         state->angular_rate_rad_s * state->angular_rate_rad_s *
             sinf(absolute_angle_rad));
    return isfinite(*acceleration_m_s2);
}

float pendulum_period_from_inertia(const pendulum_model_t *model,
                                   float inertia_about_pivot_kg_m2)
{
    if (model == NULL || !valid_positive(model->mass_kg) ||
        !valid_positive(model->pivot_to_cg_m) || !valid_positive(model->gravity_m_s2) ||
        !valid_positive(inertia_about_pivot_kg_m2)) return NAN;
    return 2.0f * PENDULUM_PI * sqrtf(inertia_about_pivot_kg_m2 /
                                       (model->mass_kg * model->gravity_m_s2 *
                                        model->pivot_to_cg_m));
}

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
