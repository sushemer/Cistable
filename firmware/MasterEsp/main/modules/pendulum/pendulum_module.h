#pragma once

#include <stdbool.h>

typedef struct {
    float mass_kg;
    float pivot_to_cg_m;
    float gravity_m_s2;
    float period_s;
} pendulum_measurement_t;

typedef struct {
    bool valid;
    float inertia_about_pivot_kg_m2;
    float inertia_about_cg_kg_m2;
    float angular_frequency_rad_s;
} pendulum_inertia_result_t;

typedef struct {
    float mass_kg;
    float pivot_to_cg_m;
    float gravity_m_s2;
    float damping_coefficient;
} pendulum_model_t;

typedef struct {
    float angle_rad;
    float angular_rate_rad_s;
    float angular_acceleration_rad_s2;
    float position_y_m, position_z_m;
    float velocity_y_m_s, velocity_z_m_s;
    /* Inertial acceleration minus origin acceleration, in tank axes. */
    float acceleration_y_bob_m_s2, acceleration_z_bob_m_s2;
} pendulum_state_t;

/* Estimate inertia from a physical-pendulum period measurement.
 * I_pivot = T^2*m*g*d/(4*pi^2), I_cg = I_pivot - m*d^2. */
bool pendulum_estimate_inertia(const pendulum_measurement_t *measurement,
                               pendulum_inertia_result_t *result);

/* Simulate one physical-pendulum time step using semi-implicit Euler integration. */
bool pendulum_simulate_step(const pendulum_model_t *model,
                            pendulum_state_t *state,
                            float inertia_about_pivot_kg_m2,
                            float dt_s);

/* Simulate tank-fluid motion under vehicle roll and lateral acceleration. */
bool pendulum_simulate_vehicle_step(const pendulum_model_t *model,
                                    pendulum_state_t *state,
                                    float inertia_about_pivot_kg_m2,
                                    float chassis_roll_rad,
                                    float lateral_accel_m_s2,
                                    float dt_s);

/* Horizontal bob acceleration relative to the chassis, in m/s^2. */
bool pendulum_lateral_acceleration(const pendulum_model_t *model,
                                   const pendulum_state_t *state,
                                   float inertia_about_pivot_kg_m2,
                                   float chassis_roll_rad,
                                   float lateral_accel_m_s2,
                                   float *acceleration_m_s2);

/* Small-angle period implied by a model and pivot inertia. */
float pendulum_period_from_inertia(const pendulum_model_t *model,
                                   float inertia_about_pivot_kg_m2);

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
