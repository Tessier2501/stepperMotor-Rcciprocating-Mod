#ifndef APP_CORE_H
#define APP_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "app_params.h"
#include "app_view.h"

#define APP_BATTERY_LOW_MV 20000U

typedef enum
{
    APP_STATE_MANUAL = 0,
    APP_STATE_HOMING,
    APP_STATE_MENU,
    APP_STATE_EDIT,
    APP_STATE_WELD,
    APP_STATE_LOW_VOLTAGE,
    APP_STATE_ERROR
} app_state_t;

typedef enum
{
    APP_WELD_NONE = 0,
    APP_WELD_TO_TOP,
    APP_WELD_TO_BOTTOM,
    APP_WELD_PRE_DELAY,
    APP_WELD_OC,
    APP_WELD_POST_DELAY,
    APP_WELD_RETURN_TOP
} app_weld_phase_t;

typedef struct
{
    bool up_pressed;
    bool down_pressed;
    bool trig_pressed;
    bool origin_active;
    bool foot_pressed;
    uint16_t battery_mv;
} app_input_t;

typedef struct
{
    app_state_t state;
    bool homed;
    app_param_index_t selected_param;
    app_param_index_t edit_param;
    int32_t position;
    bool moving;
    bool jogging;
    uint16_t battery_mv;
    bool battery_low;
    app_weld_phase_t weld_phase;
} app_core_status_t;

void AppCore_Init(uint32_t now_ms, const app_input_t *input);
void AppCore_Process(uint32_t now_ms, const app_input_t *input);
void AppCore_OnPulse(void);
void AppCore_GetView(app_view_state_t *view);
void AppCore_GetStatus(app_core_status_t *status);

#endif
