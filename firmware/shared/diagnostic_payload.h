#ifndef CISTABLE_DIAGNOSTIC_PAYLOAD_H
#define CISTABLE_DIAGNOSTIC_PAYLOAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "master_telemetry_payload.h"

#define DIAGNOSTIC_MAGIC UINT32_C(0x31474944)
#define DIAGNOSTIC_VERSION 1U

enum {
    DIAG_IMU_ONLINE = 1U << 0, DIAG_IMU_ORIENTATION = 1U << 1,
    DIAG_IMU_ACCELERATION = 1U << 2, DIAG_IMU_GYRO = 1U << 3,
};
enum {
    DIAG_GPS_RMC = 1U << 0, DIAG_GPS_RMC_STATUS = 1U << 1,
    DIAG_GPS_RMC_DATA = 1U << 2, DIAG_GPS_DATE = 1U << 3,
    DIAG_GPS_GGA = 1U << 4, DIAG_GPS_GGA_DATA = 1U << 5,
    DIAG_GPS_SPEED_USABLE = 1U << 6, DIAG_GPS_SIMULATED = 1U << 7,
};
enum {
    DIAG_STATIC_RISK = 1U << 0, DIAG_DYNAMIC_RISK = 1U << 1,
    DIAG_PITCH_RISK = 1U << 2, DIAG_SPEED_RISK = 1U << 3,
    DIAG_LTR_DEGRADED = 1U << 4, DIAG_LONG_WAVE_RISK = 1U << 5,
    DIAG_WATER_SIMULATED = 1U << 6, DIAG_CONFIG_VALID = 1U << 7,
    DIAG_REAR_ONLINE = 1U << 8,
};
enum { DIAG_CAL_WAITING = 0, DIAG_CAL_COLLECTING = 1, DIAG_CAL_READY = 2 };

/* Versioned wire format. Never reinterpret a radio buffer as this structure. */
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t reserved;
    uint16_t size;
    uint32_t boot_id;
    uint32_t sequence;
    int64_t master_us;
    MasterTelemetryPayload telemetry;
    struct __attribute__((packed)) {
        int64_t sample_us;
        uint16_t flags;
        uint16_t reserved;
        float roll_deg, pitch_deg, yaw_deg;
        float ax, ay, az;
        float gx, gy, gz;
    } imu;
    struct __attribute__((packed)) {
        int64_t rmc_received_us, gga_received_us;
        uint32_t rmc_time_ms, gga_time_ms;
        float latitude_deg, longitude_deg, speed_kmh, hdop;
        uint32_t rmc_age_ms, gga_age_ms, epoch_skew_ms;
        uint8_t satellites, fix_quality, validation_state, flags;
    } gps;
    struct __attribute__((packed)) {
        float front_roll_deg, front_pitch_deg, rear_roll_deg, rear_pitch_deg;
        float front_ay, rear_ay;
        float ltr_static, ltr_dynamic, bank_deg, suspension_deg;
        float pitch_ltr, predicted_pitch_ltr, max_safe_speed_kmh;
        float min_turn_radius_m, critical_ltr_threshold, water_cm, water_gallons;
    } results;
    uint16_t result_flags;
    uint8_t front_calibration, rear_calibration;
    uint32_t stationary_ms;
} DiagnosticPayload;

static inline bool diagnostic_decode(const uint8_t *data, size_t length,
                                     DiagnosticPayload *output)
{
    if (!data || !output || length != sizeof(*output)) return false;
    DiagnosticPayload decoded;
    memcpy(&decoded, data, sizeof(decoded));
    if (decoded.magic != DIAGNOSTIC_MAGIC ||
        decoded.version != DIAGNOSTIC_VERSION || decoded.size != sizeof(decoded) ||
        decoded.telemetry.magic != MASTER_TELEMETRY_MAGIC || decoded.master_us < 0 ||
        decoded.front_calibration > DIAG_CAL_READY ||
        decoded.rear_calibration > DIAG_CAL_READY) return false;
    *output = decoded;
    return true;
}

#ifdef __cplusplus
static_assert(sizeof(DiagnosticPayload) == 250U, "ESP-NOW v1 payload limit");
#else
_Static_assert(sizeof(DiagnosticPayload) == 250U, "ESP-NOW v1 payload limit");
#endif
#endif
