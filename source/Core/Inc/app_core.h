#ifndef APP_CORE_H
#define APP_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "app_params.h"

#define APP_VBUS_UV_MV            20000U
#define APP_VBUS_OV_MV            28000U
#define APP_VBUS_UV_RECOVERY_MV   21000U
#define APP_VBUS_OV_RECOVERY_MV   27000U
#define APP_VBUS_ALARM_SAMPLES    4U
#define APP_VBUS_RECOVERY_SAMPLES 8U
#define APP_VBUS_SAMPLE_PERIOD_MS 100U

typedef enum
{
    APP_STATE_MANUAL = 0,
    APP_STATE_HOMING,
    APP_STATE_READY,
    APP_STATE_WELDING,
    APP_STATE_VOLTAGE_FAULT,
    APP_STATE_HOMING_FAULT
} app_state_t;

typedef enum
{
    APP_VOLTAGE_NONE = 0,
    APP_VOLTAGE_UNDER,
    APP_VOLTAGE_OVER
} app_voltage_condition_t;

typedef enum
{
    APP_ALARM_ACTION_NONE = 0,
    APP_ALARM_ACTION_COMPLETE_WELD,
    APP_ALARM_ACTION_RETURN_TOP,
    APP_ALARM_ACTION_HOMING,
    APP_ALARM_ACTION_HOLD
} app_alarm_action_t;

typedef enum
{
    APP_WELD_NONE = 0,
    APP_WELD_TO_TOP,
    APP_WELD_TO_BOTTOM,
    APP_WELD_PRE_DELAY,
    APP_WELD_OC,
    APP_WELD_POST_DELAY,
    APP_WELD_PRESSURE_DELAY,
    APP_WELD_RETURN_TOP,
    APP_WELD_ROTATE,
    APP_WELD_ROTATE_ZERO
} app_weld_phase_t;

typedef struct
{
    bool up_pressed;
    bool down_pressed;
    bool ok_pressed;
    bool trigger_pressed;
    bool trigger_allowed;
    bool limit_active;
#if APP_AXIS_COUNT > 1U
    bool rotation_limit_active;
#endif
    uint16_t vbus_mv;
} app_input_t;

typedef struct
{
    app_state_t state;
    bool homed;
    int32_t position;
    bool moving;
    bool jogging;
    bool motor_enabled;
    bool step_low;
    uint16_t vbus_mv;
    app_voltage_condition_t voltage_condition;
    bool weld_committed;
    app_alarm_action_t alarm_action;
    app_weld_phase_t weld_phase;
#if APP_AXIS_COUNT > 1U
    bool translation_homed;
    bool rotation_homed;
    int32_t rotation_position;
    bool rotation_moving;
    bool rotation_jogging;
    bool rotation_step_low;
#endif
} app_core_status_t;

void AppCore_Init(uint32_t now_ms, const app_input_t *input);
void AppCore_Process(uint32_t now_ms, const app_input_t *input);
void AppCore_GetStatus(app_core_status_t *status);
void AppCore_EnterManual(void);
bool AppCore_PreviewPosition(int32_t target_pos);

#endif
