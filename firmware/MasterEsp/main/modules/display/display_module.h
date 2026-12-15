#include <stdbool.h>

#include "tank_payload.h"
#include "imu_bno085.h"
#include "gps_module.h"

typedef struct {
    float roll_deg;
    float pitch_deg;
    float roll_avg_deg;
    float pitch_avg_deg;
    float lateral_accel_m_s2;
    float ltr;
    float ltr_static;
    float ltr_dynamic;
    float bank_angle_deg;
    float suspension_roll_deg;
    float pitch_ltr;
    float predicted_pitch_ltr;
    float water_level_cm;
    float water_gallons;
    float water_percent;
    float speed_kmh;
    float max_safe_speed_kmh;
    float min_turn_radius_m;
    float predicted_ltr;
    float critical_ltr_threshold;
    bool imu_local_ok;
    bool imu_local_complete; /* Orientación, aceleración y giro vigentes; solo diagnóstico LCD. */
    bool imu_remote_ok;
    bool speed_valid;
    bool gps_fix_valid;
    bool water_ok;
    bool rear_online;
    bool static_risk;
    bool speed_turn_risk;
    bool dynamic_risk;
    bool pitch_risk;
    bool config_valid;
    bool ltr_degraded;
    bool speed_simulated;
    bool water_simulated;
    uint8_t risk_state;
    uint8_t vehicle_profile; /* Perfil realmente aplicado: 0 pequeño, 1 grande. */
    uint8_t front_calibration;
    uint8_t rear_calibration;
    uint32_t tare_epoch, front_window_ms, rear_window_ms;
    uint32_t front_samples, rear_samples;
    bool rear_timestamped, rear_restart_hold;
    uint8_t front_calibration_reason, rear_calibration_reason;
} display_telemetry_t;

void display_module_start(void);
void display_module_update(const gps_module_snapshot_t *gps,
                           const display_telemetry_t *telemetry);
void telemetry_tare_sensors(void);
bool telemetry_select_vehicle_profile(unsigned model);
unsigned telemetry_vehicle_profile(void);
#pragma once
