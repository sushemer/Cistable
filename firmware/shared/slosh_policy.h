#pragma once
#include <stdbool.h>
#include <math.h>

/* Validate configurable level thresholds in their shared units. */
static inline bool slosh_thresholds_valid(float enter, float leave_low, float leave_high)
{
    return isfinite(enter) && isfinite(leave_low) && isfinite(leave_high) &&
           leave_low >= 0.0f && leave_low <= enter && enter < leave_high;
}
