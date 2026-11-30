#ifndef APP_UNITS_H
#define APP_UNITS_H

#include <stdint.h>

#define APP_MOTOR_FULL_STEPS_PER_REV 200U
#define APP_MOTOR_MICROSTEPS         8U
#define APP_SCREW_LEAD_MM            5U
#define APP_PULSES_PER_MM            320U

#define APP_TOP_LIMIT_MM             1U
#define APP_BOTTOM_LIMIT_MM          11U
#define APP_DEFAULT_TOP_MM           1U
#define APP_DEFAULT_BOTTOM_MM        6U
#define APP_MAX_STROKE_MM            (APP_BOTTOM_LIMIT_MM - APP_TOP_LIMIT_MM)

_Static_assert(APP_MOTOR_FULL_STEPS_PER_REV * APP_MOTOR_MICROSTEPS == 1600U,
               "pulses per revolution");
_Static_assert((APP_MOTOR_FULL_STEPS_PER_REV * APP_MOTOR_MICROSTEPS) %
                   APP_SCREW_LEAD_MM == 0U,
               "pulses per mm");

static inline int32_t AppUnits_PulsesToCentiMm(int32_t pulses)
{
    return (int32_t)(((int64_t)pulses * 100) / APP_PULSES_PER_MM);
}

static inline uint16_t AppUnits_PpsToCentiMmPerSec(uint16_t pps)
{
    return (uint16_t)(((uint32_t)pps * 100U) / APP_PULSES_PER_MM);
}

#endif
