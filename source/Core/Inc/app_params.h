#ifndef APP_PARAMS_H
#define APP_PARAMS_H

#include <stdbool.h>
#include <stdint.h>

#include "app_units.h"

#define APP_PARAMS_DEFAULT_SPEED_PPS       405U        /* placeholder */
#define APP_PARAMS_MIN_SPEED_PPS           185U
#define APP_PARAMS_MAX_SPEED_PPS           23225U
#define APP_PARAMS_DEFAULT_PULSE_WIDTH_MS  100U        /* placeholder */
#define APP_PARAMS_DEFAULT_PRE_DELAY_MS    300U        /* placeholder */
#define APP_PARAMS_DEFAULT_POST_DELAY_MS   300U        /* placeholder */
#define APP_PARAMS_MAX_TIME_MS             60000U
#define APP_PARAMS_FACTORY_BOTTOM_POS \
    (-((int32_t)(APP_DEFAULT_BOTTOM_MM * APP_PULSES_PER_MM)))    /* placeholder */
#define APP_PARAMS_FACTORY_TOP_POS \
    (-((int32_t)(APP_DEFAULT_TOP_MM * APP_PULSES_PER_MM)))       /* placeholder */
#define APP_PARAMS_MIN_BOTTOM_POS \
    (-((int32_t)(APP_BOTTOM_LIMIT_MM * APP_PULSES_PER_MM)))      /* placeholder */
#define APP_PARAMS_MAX_TOP_POS \
    (-((int32_t)(APP_TOP_LIMIT_MM * APP_PULSES_PER_MM)))         /* placeholder */

typedef enum
{
    APP_PARAM_DOWN_SPEED = 0,
    APP_PARAM_UP_SPEED,
    APP_PARAM_BOTTOM,
    APP_PARAM_TOP,
    APP_PARAM_PULSE_WIDTH,
    APP_PARAM_COUNT
} app_param_index_t;

typedef struct
{
    int32_t bottom_pos;
    int32_t top_pos;
    uint16_t down_speed_pps;
    uint16_t up_speed_pps;
    uint16_t pulse_width_ms;
    uint16_t pre_delay_ms;
    uint16_t post_delay_ms;
    uint32_t valid;
} app_params_t;

void AppParams_Init(void);
const app_params_t *AppParams_Get(void);
bool AppParams_IsUsable(void);
bool AppParams_IsValid(const app_params_t *params);
bool AppParams_Save(const app_params_t *params);
int32_t AppParams_GetValue(const app_params_t *params, app_param_index_t index);
const char *AppParams_Label(app_param_index_t index);
const char *AppParams_Unit(app_param_index_t index);
bool AppParams_SetHiddenTimings(app_params_t *params, uint16_t pre_delay_ms,
                                uint16_t post_delay_ms);
uint16_t AppParams_GetPreDelayMs(const app_params_t *params);
uint16_t AppParams_GetPostDelayMs(const app_params_t *params);

#endif
