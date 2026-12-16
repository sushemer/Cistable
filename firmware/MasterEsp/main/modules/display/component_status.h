#pragma once

/* Solo presentación: no modifica el cálculo ni los umbrales de riesgo.
 * Incluir después de display_module.h (o del tipo equivalente en la prueba). */
#include <math.h>
#include <stddef.h>
#include <stdbool.h>
#include "diagnostic_payload.h"

enum { COMPONENT_GPS, COMPONENT_FRONT, COMPONENT_SLAVE, COMPONENT_REAR, COMPONENT_COUNT };
enum { COMPONENT_OK, COMPONENT_WAIT, COMPONENT_LIMITED, COMPONENT_MISSING, COMPONENT_UNKNOWN };

static inline unsigned component_status(unsigned component, const display_telemetry_t *t)
{
    if (t == NULL) return COMPONENT_UNKNOWN;
    switch (component) {
        case COMPONENT_GPS:
            return t->gps_fix_valid && t->speed_valid && isfinite(t->speed_kmh) &&
                   t->speed_kmh >= 0 && !t->speed_simulated ? COMPONENT_OK : COMPONENT_LIMITED;
        case COMPONENT_FRONT:
            if (!t->imu_local_ok) return COMPONENT_MISSING;
            if (!t->imu_local_complete) return COMPONENT_LIMITED;
            return t->front_calibration == DIAG_CAL_READY ? COMPONENT_OK : COMPONENT_WAIT;
        case COMPONENT_SLAVE:
            if (!t->rear_online) return COMPONENT_MISSING;
            return t->rear_timestamped ? COMPONENT_OK : COMPONENT_LIMITED;
        case COMPONENT_REAR:
            /* Sin enlace no se conoce el estado físico de la IMU trasera. */
            if (!t->rear_online) return COMPONENT_UNKNOWN;
            if (!t->rear_timestamped) return COMPONENT_LIMITED;
            if (!t->imu_remote_ok) return COMPONENT_MISSING;
            return t->rear_calibration == DIAG_CAL_READY ? COMPONENT_OK : COMPONENT_WAIT;
        default: return COMPONENT_UNKNOWN;
    }
}

static inline bool component_icon_visible(unsigned component, const display_telemetry_t *t)
{
    const unsigned state = component_status(component, t);
    if (state != COMPONENT_LIMITED && state != COMPONENT_MISSING) return false;
    /* Un problema de transporte se identifica con el enlace, sin atribuirlo a la IMU. */
    if (component == COMPONENT_REAR && (!t->rear_online || !t->rear_timestamped)) return false;
    return true;
}

static inline bool component_warning(const display_telemetry_t *t)
{
    for (unsigned i = 0; i < COMPONENT_COUNT; ++i)
        if (component_icon_visible(i, t)) return true;
    return false;
}
