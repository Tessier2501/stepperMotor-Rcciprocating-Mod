#include "app_units.h"

#include <limits.h>
#include <stddef.h>

static uint32_t AppUnits_RoundDiv(uint32_t numerator, uint32_t denominator)
{
    return (numerator + (denominator / 2U)) / denominator;
}

uint32_t AppUnits_FullStepsPerRev(const app_motor_config_t *motor)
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

uint32_t AppUnits_PulsesPerRev(const app_motor_config_t *motor)
{
    uint32_t full_steps;

    if (motor == NULL || motor->microstepping == 0U)
    {
        return 0U;
    }
    full_steps = AppUnits_FullStepsPerRev(motor);
    if (full_steps == 0U)
    {
        return 0U;
    }
    return full_steps * motor->microstepping;
}

int32_t AppUnits_MmX10ToPulses(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, int32_t mm_x10)
{
    uint32_t pulses_per_rev;
    uint32_t magnitude;
    uint32_t numerator;
    uint32_t pulses;

    if (lead_mm_x100 == 0U || mm_x10 == 0)
    {
        return 0;
    }
    pulses_per_rev = AppUnits_PulsesPerRev(motor);
    if (pulses_per_rev == 0U)
    {
        return 0;
    }

    magnitude = (mm_x10 < 0) ? 0U - (uint32_t)mm_x10 : (uint32_t)mm_x10;
    numerator = magnitude * 10U * pulses_per_rev;
    pulses = AppUnits_RoundDiv(numerator, lead_mm_x100);
    return (mm_x10 < 0) ? -(int32_t)pulses : (int32_t)pulses;
}

uint32_t AppUnits_TravelPulses(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, uint16_t travel_mm)
{
    int32_t pulses = AppUnits_MmX10ToPulses(
        motor, lead_mm_x100, (int32_t)travel_mm * 10);
    return (pulses < 0) ? 0U : (uint32_t)pulses;
}

int32_t AppUnits_PulsesToMmX10(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, int32_t pulses)
{
    int64_t divisor;
    int64_t magnitude;
    int64_t result;

    if (motor == NULL || lead_mm_x100 == 0U || pulses == 0)
    {
        return 0;
    }
    divisor = (int64_t)AppUnits_PulsesPerRev(motor) * 10;
    if (divisor == 0)
    {
        return 0;
    }
    magnitude = (pulses < 0) ? -(int64_t)pulses : (int64_t)pulses;
    result = (magnitude * lead_mm_x100 + (divisor / 2)) / divisor;
    return (pulses < 0) ? -(int32_t)result : (int32_t)result;
}

uint32_t AppUnits_MmPerSecToPps(const app_motor_config_t *motor,
                                uint16_t lead_mm_x100, uint16_t mm_per_s)
{
    uint32_t pulses_per_rev;
    uint32_t factor;
    uint32_t numerator;

    if (lead_mm_x100 == 0U || mm_per_s == 0U)
    {
        return 0U;
    }
    pulses_per_rev = AppUnits_PulsesPerRev(motor);
    if (pulses_per_rev == 0U)
    {
        return 0U;
    }

    factor = pulses_per_rev * 100U;
    if ((uint32_t)mm_per_s > UINT32_MAX / factor)
    {
        return UINT32_MAX;
    }
    numerator = (uint32_t)mm_per_s * factor;
    if (numerator > UINT32_MAX - (lead_mm_x100 / 2U))
    {
        return UINT32_MAX;
    }
    return AppUnits_RoundDiv(numerator, lead_mm_x100);
}

int32_t AppUnits_DegToPulses(const app_motor_config_t *motor, int32_t deg)
{
    uint32_t pulses_per_rev;
    uint32_t magnitude;
    uint32_t pulses;

    if (deg == 0)
    {
        return 0;
    }
    pulses_per_rev = AppUnits_PulsesPerRev(motor);
    if (pulses_per_rev == 0U)
    {
        return 0;
    }

    magnitude = (deg < 0) ? 0U - (uint32_t)deg : (uint32_t)deg;
    pulses = AppUnits_RoundDiv(magnitude * pulses_per_rev, 360U);
    return (deg < 0) ? -(int32_t)pulses : (int32_t)pulses;
}

uint32_t AppUnits_DegPerSecToPps(const app_motor_config_t *motor,
                                 uint16_t deg_per_s)
{
    uint32_t pulses_per_rev = AppUnits_PulsesPerRev(motor);

    if (pulses_per_rev == 0U || deg_per_s == 0U)
    {
        return 0U;
    }
    return AppUnits_RoundDiv((uint32_t)deg_per_s * pulses_per_rev, 360U);
}