#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float gps_speed_kmh;
    float corrected_speed_kmh;
    float speed_delta_kmh;
    float acceleration_norm_m_s2;
    uint32_t stationary_ms;
    bool imu_fresh;
    bool gps_measurement_valid;
    bool stationary_confirmed;
    bool speed_usable;
    const char *state;
} gps_imu_fusion_result_t;

void gps_imu_fusion_reset(void);

void gps_imu_fusion_update_acceleration(float ax_m_s2, float ay_m_s2,
                                        float az_m_s2, int64_t sample_time_us);

gps_imu_fusion_result_t gps_imu_fusion_evaluate(float gps_speed_kmh,
                                                bool gps_measurement_valid,
                                                int64_t gps_sample_time_us,
                                                int64_t now_us);
