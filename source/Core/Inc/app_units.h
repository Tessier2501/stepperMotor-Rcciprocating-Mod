#ifndef APP_UNITS_H
#define APP_UNITS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APP_UNITS_TOP_CLEARANCE_MM  1U
#define APP_UNITS_MIN_TRAVEL_MM     2U
#define APP_UNITS_MAX_TRAVEL_MM     100U

typedef struct
{
    uint16_t lead_mm_x100;
    uint16_t travel_mm;
    uint16_t step_angle_deg_x10;
    uint16_t microstepping;
} app_motor_config_t;

static inline uint32_t AppUnits_FullStepsPerRev(const app_motor_config_t *motor)
{
    if (motor == NULL ||
        motor->step_angle_deg_x10 == 0U ||
        motor->step_angle_deg_x10 >= 3600U ||
        (3600U % motor->step_angle_deg_x10) != 0U)
    {
        return 0U;
    }
    return 3600U / motor->step_angle_deg_x10;
}

static inline uint32_t AppUnits_PulsesPerMm(const app_motor_config_t *motor)
{
    uint32_t full_steps;
    uint64_t pulses;

    if (motor == NULL ||
        motor->lead_mm_x100 == 0U ||
        motor->microstepping == 0U)
    {
        return 0U;
    }

    full_steps = AppUnits_FullStepsPerRev(motor);
    if (full_steps == 0U)
    {
        return 0U;
    }

    pulses = ((uint64_t)full_steps * motor->microstepping * 100U) /
             motor->lead_mm_x100;
    if (pulses == 0U || pulses > UINT32_MAX)
    {
        return 0U;
    }
    return (uint32_t)pulses;
}

static inline int32_t AppUnits_CentiMmToPulses(int32_t centi_mm,
                                               uint32_t pulses_per_mm)
{
    int64_t value;

    if (pulses_per_mm == 0U)
    {
        return 0;
    }

    value = ((int64_t)centi_mm * pulses_per_mm) / 100;
    if (value > INT32_MAX)
    {
        return INT32_MAX;
    }
    if (value < INT32_MIN)
    {
        return INT32_MIN;
    }
    return (int32_t)value;
}

static inline int32_t AppUnits_PulsesToCentiMm(int32_t pulses,
                                               uint32_t pulses_per_mm)
{
    int64_t value;

    if (pulses_per_mm == 0U)
    {
        return 0;
    }
    value = ((int64_t)pulses * 100) / pulses_per_mm;
    if (value > INT32_MAX)
    {
        return INT32_MAX;
    }
    if (value < INT32_MIN)
    {
        return INT32_MIN;
    }
    return (int32_t)value;
}

static inline uint32_t AppUnits_PpsToCentiMmPerSec(uint16_t pps,
                                                   uint32_t pulses_per_mm)
{
    if (pulses_per_mm == 0U)
    {
        return 0U;
    }
    return (uint32_t)(((uint64_t)pps * 100U) / pulses_per_mm);
}

static inline uint32_t AppUnits_MmPerSecToPps(uint32_t mm_per_s,
                                              uint32_t pulses_per_mm)
{
    return mm_per_s * pulses_per_mm;
}

static inline int32_t AppUnits_TopLimitPulses(uint32_t pulses_per_mm)
{
    if (pulses_per_mm == 0U)
    {
        return 0;
    }
    return -(int32_t)((uint64_t)APP_UNITS_TOP_CLEARANCE_MM * pulses_per_mm);
}

static inline int32_t AppUnits_BottomLimitPulses(uint32_t pulses_per_mm,
                                                 uint16_t travel_mm)
{
    if (pulses_per_mm == 0U)
    {
        return 0;
    }
    return -(int32_t)((uint64_t)travel_mm * pulses_per_mm);
}

static inline uint32_t AppUnits_TravelPulses(uint32_t pulses_per_mm,
                                             uint16_t travel_mm)
{
    if (pulses_per_mm == 0U)
    {
        return 0U;
    }
    return (uint32_t)((uint64_t)travel_mm * pulses_per_mm);
}

#endif
