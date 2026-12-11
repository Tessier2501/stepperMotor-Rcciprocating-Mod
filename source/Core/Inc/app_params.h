#ifndef APP_PARAMS_H
#define APP_PARAMS_H

#include <stdbool.h>
#include <stdint.h>

#include "app_units.h"

typedef enum
{
    APP_TRIGGER_MODE_PRESSURE = 0,
    APP_TRIGGER_MODE_TIMED
} app_trigger_mode_t;

#define APP_PARAMS_MIN_SPEED_PPS           320U
#define APP_PARAMS_MAX_SPEED_PPS           22400U
#define APP_PARAMS_DEFAULT_TRIGGER_MODE    APP_TRIGGER_MODE_TIMED
#define APP_PARAMS_DEFAULT_DELAY_MS        600U
#define APP_PARAMS_DEFAULT_PRE_TRIG_MS     300U
#define APP_PARAMS_DEFAULT_TRIG_MS         100U
#define APP_PARAMS_DEFAULT_POST_TRIG_MS    300U
#define APP_PARAMS_MIN_TIME_MS             100U
#define APP_PARAMS_MAX_TIME_MS             60000U

#define APP_PARAMS_DEFAULT_SPEED_MM_S           2U
#define APP_PARAMS_DEFAULT_BOTTOM_MM            2U
#define APP_PARAMS_MOTION_START_SPEED_MM_S      2U
#define APP_PARAMS_SAFE_SPEED_MM_S              2U
#define APP_PARAMS_MANUAL_STEP_CENTI_MM         5U

#define APP_HARDWARE_DEFAULT_LEAD_MM_X100       500U
#define APP_HARDWARE_DEFAULT_TRAVEL_MM          10U
#define APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10 18U
#define APP_HARDWARE_DEFAULT_MICROSTEPPING      8U

typedef struct
{
    app_motor_config_t hardware;
    int32_t bottom_pos;
    int32_t top_pos;
    uint16_t down_speed_pps;
    uint16_t up_speed_pps;
    uint16_t delay_ms;
    uint16_t pre_trig_ms;
    uint16_t trig_ms;
    uint16_t post_trig_ms;
    app_trigger_mode_t trigger_mode;
    uint32_t valid;
} app_params_t;

void AppParams_Init(void);
const app_params_t *AppParams_Get(void);
bool AppParams_IsUsable(void);
bool AppParams_IsValid(const app_params_t *params);
bool AppParams_Save(const app_params_t *params);
bool AppParams_SetHardwareConfig(app_params_t *params,
                                 const app_motor_config_t *hardware);
uint32_t AppParams_GetPulsesPerMm(const app_params_t *params);
uint16_t AppParams_GetSafePps(const app_params_t *params);
uint16_t AppParams_GetMotionStartPps(const app_params_t *params);
uint32_t AppParams_GetManualStepPulses(const app_params_t *params);
int32_t AppParams_GetTopLimit(const app_params_t *params);
int32_t AppParams_GetBottomLimit(const app_params_t *params);

#endif
