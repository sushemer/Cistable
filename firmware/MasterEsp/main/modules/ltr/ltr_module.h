#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    float cg_height_m;
    float track_width_m;
    float gravity_m_s2;
    float minimum_value;
    float maximum_value;
} ltr_config_t;

typedef struct {
    bool valid;
    float roll_deg;
    float lateral_accel_m_s2;
    float effective_lateral_accel_m_s2;
    float raw_value;
    float value;
} ltr_result_t;

/*
 * Calculates signed Load Transfer Ratio using the model from the specification:
 *
 *   ay_effective = ay*cos(roll) + g*sin(roll)
 *   LTR          = 2*h*ay_effective/(track*g)
 *
 * ay must be linear acceleration in m/s^2; gravity must not be subtracted again.
 */
bool ltr_calculate(const ltr_config_t *config,
                   float roll_deg,
                   float lateral_accel_m_s2,
                   ltr_result_t *result);

/* Maximum lateral acceleration magnitude before either turn direction reaches |LTR|. */
bool ltr_max_safe_lateral_accel(const ltr_config_t *config,
                               float roll_deg,
                               float ltr_limit,
                               float *max_accel_m_s2);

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
