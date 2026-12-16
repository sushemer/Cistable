#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "node_runtime_config.h"

typedef struct __attribute__((packed)) {
    float roll_1, pitch_1, ay_1, water_level;
    uint8_t sensor_status_flags;
} TankPayload;

#define STATUS_IMU2_OK (1U << 0)
#define STATUS_IMU1_OK STATUS_IMU2_OK
#define STATUS_RS485_OK (1U << 1)
#define STATUS_WATER_SIMULATED (1U << 2)
#define STATUS_WATER_FIXED_FULL (1U << 3)
#define REAR_SENSOR_MAGIC UINT32_C(0x31524D49)
#define REAR_SENSOR_VERSION 1U
#define REAR_SENSOR_MAX_AGE_US NODE_MASTER_IMU_AGE_US

/* Source clocks are local to the rear node, never subtracted from the Master clock. */
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version, reserved;
    uint16_t size;
    uint32_t boot_id, sequence;
    int64_t sent_us, orientation_us, acceleration_us;
    TankPayload sample;
    float ax, az;
} RearSensorPayload;

static inline bool rear_sensor_fresh(const RearSensorPayload *p, int64_t elapsed_since_receive_us)
{
    if (elapsed_since_receive_us<0 || elapsed_since_receive_us>REAR_SENSOR_MAX_AGE_US ||
        p->orientation_us<=0 || p->acceleration_us<=0 || p->sent_us<p->orientation_us ||
        p->sent_us<p->acceleration_us) return false;
    return p->sent_us-p->orientation_us+elapsed_since_receive_us<=REAR_SENSOR_MAX_AGE_US &&
           p->sent_us-p->acceleration_us+elapsed_since_receive_us<=REAR_SENSOR_MAX_AGE_US;
}

static inline bool rear_sensor_decode(const uint8_t *data, size_t length,
                                      RearSensorPayload *output)
{
    if (!data || !output || length != sizeof(*output)) return false;
    RearSensorPayload p;
    memcpy(&p, data, sizeof(p));
    if (p.magic != REAR_SENSOR_MAGIC || p.version != REAR_SENSOR_VERSION ||
        p.size != sizeof(p) || p.sent_us <= 0 || p.orientation_us < 0 ||
        p.acceleration_us < 0 || p.orientation_us > p.sent_us ||
        p.acceleration_us > p.sent_us) return false;
    if ((p.sample.sensor_status_flags & STATUS_IMU2_OK) &&
        (p.orientation_us <= 0 || p.acceleration_us <= 0 ||
         p.sent_us-p.orientation_us > REAR_SENSOR_MAX_AGE_US ||
         p.sent_us-p.acceleration_us > REAR_SENSOR_MAX_AGE_US ||
         !isfinite(p.sample.roll_1) || !isfinite(p.sample.pitch_1) ||
         !isfinite(p.sample.ay_1) || !isfinite(p.ax) || !isfinite(p.az))) return false;
    *output = p;
    return true;
}

#ifdef __cplusplus
static_assert(sizeof(TankPayload)==17U && sizeof(RearSensorPayload)==65U, "Rear wire layout");
#else
_Static_assert(sizeof(TankPayload)==17U && sizeof(RearSensorPayload)==65U, "Rear wire layout");
#endif
