#ifndef APP_UNITS_H
#define APP_UNITS_H

#include <stdint.h>

#define APP_UNITS_TOP_CLEARANCE_MM  1U
#define APP_UNITS_MIN_TRAVEL_MM     2U
#define APP_UNITS_MAX_TRAVEL_MM     500U

typedef struct
{
    uint16_t step_angle_deg_x10;
    uint16_t microstepping;
} app_motor_config_t;

uint32_t AppUnits_FullStepsPerRev(const app_motor_config_t *motor);
uint32_t AppUnits_PulsesPerRev(const app_motor_config_t *motor);
int32_t AppUnits_MmX10ToPulses(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, int32_t mm_x10);
uint32_t AppUnits_TravelPulses(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, uint16_t travel_mm);
int32_t AppUnits_PulsesToMmX10(const app_motor_config_t *motor,
                               uint16_t lead_mm_x100, int32_t pulses);
uint32_t AppUnits_MmPerSecToPps(const app_motor_config_t *motor,
                                uint16_t lead_mm_x100, uint16_t mm_per_s);
int32_t AppUnits_DegToPulses(const app_motor_config_t *motor, int32_t deg);
uint32_t AppUnits_DegPerSecToPps(const app_motor_config_t *motor,
                                 uint16_t deg_per_s);

#endif