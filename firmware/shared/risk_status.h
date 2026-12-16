#pragma once
#include <stdbool.h>
#include <math.h>
#include "master_telemetry_payload.h"
#include "cisterna_parameters.h"

/* One policy for the screen and the recorded result. Missing inputs never
 * produce green, while available IMU evidence can still produce an alert. */
static inline uint8_t risk_status_evaluate(bool calibration_ready, bool have_imu,
    bool complete_inputs, float ltr, float dynamic_ltr, float predicted_ltr,
    float critical_threshold, bool warning)
{
    if (!calibration_ready || !have_imu || !isfinite(ltr) ||
        !isfinite(dynamic_ltr) || !isfinite(predicted_ltr)) return MASTER_RISK_UNKNOWN;
    const float critical = isfinite(critical_threshold) && critical_threshold > 0.0f ?
                           critical_threshold : CISTERNA_LTR_CRITICAL;
    /* Usar la mayor magnitud del LTR estático, dinámico y previsto. */
    const float magnitude = fmaxf(fmaxf(fabsf(ltr), fabsf(dynamic_ltr)),
                                  fabsf(predicted_ltr));
    if (magnitude >= critical) return MASTER_RISK_RED;
    if (warning || magnitude >= CISTERNA_LTR_WARNING) return MASTER_RISK_YELLOW;
    return complete_inputs ? MASTER_RISK_GREEN : MASTER_RISK_UNKNOWN;
}
