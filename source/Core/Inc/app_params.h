#ifndef APP_PARAMS_H
#define APP_PARAMS_H

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_units.h"

typedef enum
{
    APP_TRIGGER_MODE_PRESSURE = 0,
    APP_TRIGGER_MODE_TIMED
} app_trigger_mode_t;

#define APP_PARAMS_MIN_SPEED_PPS           APP_MOTION_MIN_SPEED_PPS
#define APP_PARAMS_MAX_SPEED_PPS           APP_MOTION_MAX_SPEED_PPS
#define APP_PARAMS_DEFAULT_TRIGGER_MODE    APP_TRIGGER_MODE_TIMED
#define APP_PARAMS_DEFAULT_DELAY_MS        600U
#define APP_PARAMS_DEFAULT_PRE_TRIG_MS     300U
#define APP_PARAMS_DEFAULT_TRIG_MS         100U
#define APP_PARAMS_DEFAULT_POST_TRIG_MS    300U
#define APP_PARAMS_MIN_TIME_MS             100U
#define APP_PARAMS_MAX_TIME_MS             60000U

#define APP_PARAMS_DEFAULT_SPEED_MM_S           2U
#define APP_PARAMS_DEFAULT_BOTTOM_MM_X10       (-20)
#define APP_PARAMS_DEFAULT_TOP_MM_X10          (-10)
#define APP_PARAMS_MOTION_START_SPEED_MM_S      2U
#define APP_PARAMS_SAFE_SPEED_MM_S              2U

#define APP_PARAMS_MIN_ROT_ANGLE_DEG       1U
#define APP_PARAMS_MAX_ROT_ANGLE_DEG       90U
#define APP_PARAMS_DEFAULT_ROT_ANGLE_DEG   45U
#define APP_PARAMS_MIN_WELD_COUNT          1U
#define APP_PARAMS_MAX_WELD_COUNT          3U
#define APP_PARAMS_DEFAULT_WELD_COUNT      3U

#define APP_HARDWARE_DEFAULT_LEAD_MM_X100       500U
#define APP_HARDWARE_DEFAULT_TRAVEL_MM          10U
#define APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10 18U
#define APP_HARDWARE_DEFAULT_MICROSTEPPING      8U
#define APP_HARDWARE_DEFAULT_MOTOR2_MICROSTEPPING 16U

typedef struct
{
    uint16_t lead_mm_x100;
    uint16_t travel_mm;
    app_motor_config_t motor_1;
#if APP_AXIS_COUNT > 1U
    app_motor_config_t motor_2;
#endif
} app_hardware_config_t;

typedef struct
{
    app_hardware_config_t hardware;
    int16_t bottom_pos_mm_x10;
    int16_t top_pos_mm_x10;
    uint16_t down_speed_mm_s;
    uint16_t up_speed_mm_s;
    uint16_t delay_ms;
    uint16_t pre_trig_ms;
    uint16_t trig_ms;
    uint16_t post_trig_ms;
#if APP_AXIS_COUNT > 1U
    uint8_t rot_angle_deg;
    uint8_t weld_count;
#endif
    app_trigger_mode_t trigger_mode;
    uint32_t valid;
} app_params_t;

void AppParams_Init(void);
const app_params_t *AppParams_Get(void);
bool AppParams_IsUsable(void);
bool AppParams_IsValid(const app_params_t *params);
bool AppParams_Save(const app_params_t *params);
bool AppParams_SetHardwareConfig(app_params_t *params,
                                 const app_hardware_config_t *hardware);
uint16_t AppParams_GetSafePps(const app_params_t *params);
uint16_t AppParams_GetMotionStartPps(const app_params_t *params);
uint32_t AppParams_GetManualStepPulses(const app_params_t *params);
uint16_t AppParams_GetMinSpeedMmPerS(const app_params_t *params);
uint16_t AppParams_GetMaxSpeedMmPerS(const app_params_t *params);
int32_t AppParams_GetTopLimitPulses(const app_params_t *params);
int32_t AppParams_GetBottomLimitPulses(const app_params_t *params);
const uint16_t *AppParams_GetLeadOptions(uint8_t *count);
const uint16_t *AppParams_GetStepAngleOptions(uint8_t *count);
const uint16_t *AppParams_GetMicrosteppingOptions(uint8_t *count);

#endif