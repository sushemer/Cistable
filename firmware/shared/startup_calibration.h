#ifndef CISTABLE_STARTUP_CALIBRATION_H
#define CISTABLE_STARTUP_CALIBRATION_H

#include <stdbool.h>
#include <stdint.h>
#include <math.h>
#include "cisterna_parameters.h"

#define STARTUP_CALIBRATION_WINDOW_US (INT64_C(1000) * CONFIG_CISTERNA_CAL_WINDOW_MS)
#define STARTUP_CALIBRATION_MAX_GAP_US (INT64_C(1000) * CONFIG_CISTERNA_CAL_MAX_GAP_MS)
#define STARTUP_CALIBRATION_ANGLE_RANGE_DEG (CONFIG_CISTERNA_CAL_ANGLE_MILLIDEG / 1000.0f)
#define STARTUP_CALIBRATION_ACCEL_M_S2 (CONFIG_CISTERNA_CAL_ACCEL_MM_S2 / 1000.0f)
#define STARTUP_CALIBRATION_GYRO_RAD_S (CONFIG_CISTERNA_CAL_GYRO_MRAD_S / 1000.0f)

enum {
    CAL_REASON_NO_DATA, CAL_REASON_STABLE, CAL_REASON_ACCELERATION,
    CAL_REASON_GYRO, CAL_REASON_GPS_MOVING, CAL_REASON_ANGLE,
    CAL_REASON_GAP, CAL_REASON_READY
};

typedef struct {
    int64_t first_us, last_us;
    unsigned samples;
    float roll_sum, pitch_sum, roll_min, roll_max, pitch_min, pitch_max;
    float roll_offset, pitch_offset;
    bool ready;
    uint8_t reason, last_reset_reason;
    uint32_t resets;
} startup_calibration_t;

static inline void startup_calibration_reset_window(startup_calibration_t *state)
{
    state->first_us = state->last_us = 0;
    state->samples = 0;
    state->roll_sum = state->pitch_sum = 0.0f;
}

static inline void startup_calibration_invalidate(startup_calibration_t *state, uint8_t reason)
{
    if (state->samples) ++state->resets;
    startup_calibration_reset_window(state);
    state->reason = state->last_reset_reason = reason;
}

static inline const char *startup_calibration_reason(uint8_t reason)
{
    switch (reason) {
        case CAL_REASON_STABLE: return "MUESTRAS ESTABLES";
        case CAL_REASON_ACCELERATION: return "MOVIMIENTO ACELERACION";
        case CAL_REASON_GYRO: return "MOVIMIENTO GIRO";
        case CAL_REASON_GPS_MOVING: return "GPS INDICA MOVIMIENTO";
        case CAL_REASON_ANGLE: return "CAMBIO DE INCLINACION";
        case CAL_REASON_GAP: return "MUESTRAS INTERRUMPIDAS";
        case CAL_REASON_READY: return "REFERENCIA LISTA";
        default: return "SIN DATOS IMU VALIDOS";
    }
}

static inline uint32_t startup_calibration_elapsed_ms(const startup_calibration_t *state)
{
    return state->samples && state->last_us >= state->first_us ?
        (uint32_t)((state->last_us-state->first_us)/1000) : 0;
}


#if CONFIG_CISTERNA_CAL_CONSOLE_ENABLED
static inline bool startup_tare_command(const char *line)
{
    if(!line)return false;
    while(*line==' '||*line=='\t'||*line=='\r'||*line=='\n')++line;
    if(*line!='t'&&*line!='T')return false;
    ++line;
    while(*line==' '||*line=='\t'||*line=='\r'||*line=='\n')++line;
    return *line=='\0';
}
#endif

/* Stability is a necessary check, not proof of rest: start physically stopped
 * on the intended level reference. GPS is optional and never zeroed here. */
static inline bool startup_calibration_push(startup_calibration_t *state,
    int64_t sample_us, float roll, float pitch, float acceleration_norm,
    bool gyro_available, float gyro_norm, bool gps_speed_valid, float gps_speed,
    unsigned minimum_samples)
{
    if (state->ready) return true;
    if (sample_us <= 0 || !isfinite(roll) || !isfinite(pitch) ||
        !isfinite(acceleration_norm) || acceleration_norm < 0 ||
        (gyro_available && (!isfinite(gyro_norm) || gyro_norm < 0))) {
        startup_calibration_invalidate(state, CAL_REASON_NO_DATA);
        return false;
    }
    if (acceleration_norm > STARTUP_CALIBRATION_ACCEL_M_S2 ||
        (gyro_available && gyro_norm > STARTUP_CALIBRATION_GYRO_RAD_S) ||
        (gps_speed_valid && (!isfinite(gps_speed) || gps_speed < 0 || gps_speed > CISTERNA_CAL_MOVING_KMH))) {
        startup_calibration_invalidate(state,
            gps_speed_valid && (!isfinite(gps_speed) || gps_speed < 0 || gps_speed > CISTERNA_CAL_MOVING_KMH) ? CAL_REASON_GPS_MOVING :
            acceleration_norm > STARTUP_CALIBRATION_ACCEL_M_S2 ? CAL_REASON_ACCELERATION : CAL_REASON_GYRO);
        return false;
    }
    if (sample_us == state->last_us) return false;
    if (state->samples && (sample_us < state->last_us ||
        sample_us - state->last_us > STARTUP_CALIBRATION_MAX_GAP_US)) {
        startup_calibration_invalidate(state, CAL_REASON_GAP);
    }
    if (state->samples &&
        (fmaxf(state->roll_max, roll) - fminf(state->roll_min, roll) > STARTUP_CALIBRATION_ANGLE_RANGE_DEG ||
         fmaxf(state->pitch_max, pitch) - fminf(state->pitch_min, pitch) > STARTUP_CALIBRATION_ANGLE_RANGE_DEG)) {
        startup_calibration_invalidate(state, CAL_REASON_ANGLE);
    }
    if (!state->samples) {
        state->first_us = sample_us;
        state->roll_min = state->roll_max = roll;
        state->pitch_min = state->pitch_max = pitch;
    }
    state->roll_min = fminf(state->roll_min, roll);
    state->roll_max = fmaxf(state->roll_max, roll);
    state->pitch_min = fminf(state->pitch_min, pitch);
    state->pitch_max = fmaxf(state->pitch_max, pitch);
    state->last_us = sample_us;
    state->roll_sum += roll;
    state->pitch_sum += pitch;
    ++state->samples;
    state->reason = CAL_REASON_STABLE;
    if (state->samples >= minimum_samples &&
        sample_us - state->first_us >= STARTUP_CALIBRATION_WINDOW_US) {
        state->roll_offset = state->roll_sum / state->samples;
        state->pitch_offset = state->pitch_sum / state->samples;
        state->ready = true;
        state->reason = CAL_REASON_READY;
    }
    return state->ready;
}
#endif
