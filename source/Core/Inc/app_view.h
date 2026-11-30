#ifndef APP_VIEW_H
#define APP_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#include "app_params.h"

#define APP_VIEW_WIDTH  160U
#define APP_VIEW_HEIGHT 80U

typedef enum
{
    APP_VIEW_SCREEN_MANUAL = 0,
    APP_VIEW_SCREEN_HOMING,
    APP_VIEW_SCREEN_MENU,
    APP_VIEW_SCREEN_EDIT,
    APP_VIEW_SCREEN_WELD,
    APP_VIEW_SCREEN_LOW_VOLTAGE,
    APP_VIEW_SCREEN_ERROR
} app_view_screen_t;

typedef struct
{
    app_view_screen_t screen;
    app_param_index_t selected_param;
    app_param_index_t edit_param;
    app_params_t params;
    app_params_t edit_old;
    app_params_t edit_new;
    uint16_t battery_decivolts;
    bool battery_low;
} app_view_state_t;

void AppView_Render(const app_view_state_t *state);

#endif
