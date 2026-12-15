#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "startup_calibration.h"
#define CALIBRATION_MAGIC UINT32_C(0x314C4143)

typedef struct __attribute__((packed)) {
    float roll_zero_deg,pitch_zero_deg;
    uint32_t samples,window_ms,resets;
    uint8_t state,reason,last_reset_reason,reserved;
} CalibrationNode;
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version,reserved;
    uint16_t size;
    uint32_t boot_id,epoch;
    int64_t master_us;
    CalibrationNode front,rear;
    uint8_t gps_state,rear_timestamped,rear_restart_hold,config_valid;
} CalibrationPayload;

static inline CalibrationNode calibration_node(const startup_calibration_t *s)
{
    CalibrationNode n;memset(&n,0,sizeof(n));
    n.roll_zero_deg=s->ready?s->roll_offset:NAN;n.pitch_zero_deg=s->ready?s->pitch_offset:NAN;
    n.samples=s->samples;n.window_ms=startup_calibration_elapsed_ms(s);n.resets=s->resets;
    n.state=s->ready?2:s->samples?1:0;n.reason=s->reason;n.last_reset_reason=s->last_reset_reason;
    return n;
}
static inline bool calibration_decode(const uint8_t *data,size_t length,CalibrationPayload *out)
{
    if(!data||!out||length!=sizeof(*out))return false;
    CalibrationPayload p;memcpy(&p,data,sizeof(p));
    if(p.magic!=CALIBRATION_MAGIC||p.version!=1||p.size!=sizeof(p)||p.master_us<=0||
       p.front.state>2||p.rear.state>2||p.gps_state>4||p.rear_timestamped>1||p.rear_restart_hold>1||p.config_valid>1)return false;
    /* La política de duración/muestras pertenece al Master y puede configurarse.
     * El receptor valida estructura y datos, sin volver a imponer los defaults 3 s / 30 / 15. */
    if((p.front.state==2 && (!isfinite(p.front.roll_zero_deg)||!isfinite(p.front.pitch_zero_deg)||!p.front.samples||!p.front.window_ms))||
       (p.rear.state==2 && (!isfinite(p.rear.roll_zero_deg)||!isfinite(p.rear.pitch_zero_deg)||!p.rear.samples||!p.rear.window_ms)))return false;
    *out=p;return true;
}
#ifdef __cplusplus
static_assert(sizeof(CalibrationPayload)==76,"Calibration wire layout");
#else
_Static_assert(sizeof(CalibrationPayload)==76,"Calibration wire layout");
#endif
