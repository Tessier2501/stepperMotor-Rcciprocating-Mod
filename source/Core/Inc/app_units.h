#ifndef APP_UNITS_H
#define APP_UNITS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APP_UNITS_TOP_CLEARANCE_MM  1U
#define APP_UNITS_DEFAULT_TOP_MM    1U
#define APP_UNITS_DEFAULT_BOTTOM_MM 6U
#define APP_UNITS_MIN_TRAVEL_MM     2U

typedef struct
{
    uint16_t lead_mm_x100;
    uint16_t travel_mm;
    uint16_t step_angle_deg_x10;
    uint16_t microstepping;
    uint16_t gear_ratio_x100;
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
        motor->microstepping == 0U ||
        motor->gear_ratio_x100 == 0U)
    {
        return 0U;
    }

    full_steps = AppUnits_FullStepsPerRev(motor);
    if (full_steps == 0U)
    {
        return 0U;
    }

    pulses = ((uint64_t)full_steps * motor->microstepping *
              motor->gear_ratio_x100) / motor->lead_mm_x100;
    if (pulses == 0U || pulses > UINT32_MAX)
    {
        return 0U;
    }
    return (uint32_t)pulses;
}

static inline bool AppUnits_MotorConfigValid(const app_motor_config_t *motor)
{
    uint32_t pulses_per_mm;

    if (motor == NULL ||
        motor->travel_mm < APP_UNITS_MIN_TRAVEL_MM ||
        motor->step_angle_deg_x10 == 0U ||
        motor->microstepping == 0U ||
        motor->gear_ratio_x100 == 0U)
    {
        return false;
    }

    pulses_per_mm = AppUnits_PulsesPerMm(motor);
    if (pulses_per_mm == 0U)
    {
        return false;
    }

    return ((uint64_t)motor->travel_mm * pulses_per_mm) <= INT32_MAX;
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

static inline int32_t AppUnits_TopLimitPulses(const app_motor_config_t *motor)
{
    uint32_t pulses_per_mm = AppUnits_PulsesPerMm(motor);

    if (pulses_per_mm == 0U)
    {
        return 0;
    }
    return -AppUnits_CentiMmToPulses(
        (int32_t)(APP_UNITS_TOP_CLEARANCE_MM * 100U), pulses_per_mm);
}

static inline int32_t AppUnits_BottomLimitPulses(const app_motor_config_t *motor)
{
    uint32_t pulses_per_mm = AppUnits_PulsesPerMm(motor);

    if (motor == NULL || pulses_per_mm == 0U)
    {
        return 0;
    }
    return -AppUnits_CentiMmToPulses((int32_t)motor->travel_mm * 100,
                                     pulses_per_mm);
}

static inline uint32_t AppUnits_TravelPulses(const app_motor_config_t *motor)
{
    uint32_t pulses_per_mm = AppUnits_PulsesPerMm(motor);
    int32_t pulses;

    if (motor == NULL || pulses_per_mm == 0U)
    {
        return 0U;
    }
    pulses = AppUnits_CentiMmToPulses((int32_t)motor->travel_mm * 100,
                                      pulses_per_mm);
    return (pulses > 0) ? (uint32_t)pulses : 0U;
}

#endif
