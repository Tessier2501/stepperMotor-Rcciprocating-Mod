#ifndef APP_MOTION_H
#define APP_MOTION_H

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"

#define APP_MOTION_TIMER_CLOCK_HZ       12000000UL
#define APP_MOTION_PULSE_WIDTH_TICKS    36U
#define APP_MOTION_MAX_PERIOD_TICKS     65536UL

typedef enum
{
    APP_MOTION_DIR_NEGATIVE = 0,
    APP_MOTION_DIR_POSITIVE = 1
} app_motion_dir_t;

void AppMotion_Init(void);
bool AppMotion_StartJog(uint8_t axis, app_motion_dir_t direction,
                        uint16_t speed_pps);
bool AppMotion_StartMoveTo(uint8_t axis, int32_t target_pos,
                           uint16_t speed_pps, uint16_t ramp_start_pps);
bool AppMotion_StartRelative(uint8_t axis, app_motion_dir_t direction,
                             uint32_t steps, uint16_t speed_pps,
                             uint16_t ramp_start_pps);
void AppMotion_Stop(uint8_t axis);
void AppMotion_StopAll(void);
void AppMotion_OnPulse(uint8_t axis);
bool AppMotion_IsMoving(uint8_t axis);
bool AppMotion_IsJogging(uint8_t axis);
bool AppMotion_TakeDone(uint8_t axis);
int32_t AppMotion_GetPosition(uint8_t axis);
void AppMotion_SetPosition(uint8_t axis, int32_t position);
bool AppMotion_SetBounds(uint8_t axis, bool enabled,
                         int32_t min_position, int32_t max_position);
uint32_t AppMotion_GetPulseCount(uint8_t axis);

#endif