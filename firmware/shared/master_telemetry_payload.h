#ifndef MASTER_TELEMETRY_PAYLOAD_H
#define MASTER_TELEMETRY_PAYLOAD_H

#include <stdint.h>

#define MASTER_TELEMETRY_MAGIC 0x4D544C52UL

enum {
    MASTER_SENSOR_QUALITY_IMU1_OK = 1U << 0,
    MASTER_SENSOR_QUALITY_IMU2_OK = 1U << 1,
    MASTER_SENSOR_QUALITY_GPS_OK = 1U << 2,
    MASTER_SENSOR_QUALITY_WATER_OK = 1U << 3,
};

enum {
    MASTER_RISK_GREEN = 0,
    MASTER_RISK_YELLOW = 1,
    MASTER_RISK_RED = 2,
    MASTER_RISK_UNKNOWN = 3,
};

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t gps_time_valid;
    uint16_t utc_year;
    uint8_t utc_month;
    uint8_t utc_day;
    uint8_t utc_hour;
    uint8_t utc_min;
    uint8_t utc_sec;
    float speed_kmh;
    float ltr_signed;
    float ltr_abs;
    float ltr_predicted;
    float ay_effective_ms2;
    float roll_avg_deg;
    float pitch_avg_deg;
    float water_level_pct;
    uint8_t current_risk_state;
    uint8_t sensor_quality;
} MasterTelemetryPayload;

#if defined(__cplusplus)
static_assert(sizeof(MasterTelemetryPayload) == 46U,
              "MasterTelemetryPayload must be binary-compatible between nodes");
#else
_Static_assert(sizeof(MasterTelemetryPayload) == 46U,
               "MasterTelemetryPayload must be binary-compatible between nodes");
#endif

#endif
