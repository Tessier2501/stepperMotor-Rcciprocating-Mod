#include "ui_edit.h"
#include "ui_param.h"

#include <limits.h>
#include <string.h>

typedef enum
{
    UI_EDIT_NONE = 0,
    UI_EDIT_SOFTWARE,
    UI_EDIT_HARDWARE
} ui_edit_mode_t;

static ui_edit_mode_t s_mode;
static app_params_t s_base;
static app_params_t s_draft;

static int32_t UiEdit_ClampAdd(int32_t current, int64_t delta,
                               int32_t minimum, int32_t maximum)
{
    int64_t value = (int64_t)current + delta;

    if (value < minimum)
    {
        return minimum;
    }
    if (value > maximum)
    {
        return maximum;
    }
    return (int32_t)value;
}

static uint16_t UiEdit_CycleOption(const uint16_t *options, uint8_t count,
                                   uint16_t current, int32_t steps)
{
    int32_t index = -1;

    for (uint8_t i = 0U; i < count; i++)
    {
        if (options[i] == current)
        {
            index = (int32_t)i;
            break;
        }
    }
    if (index < 0)
    {
        index = 0;
    }
    index = (index + steps) % count;
    if (index < 0)
    {
        index += count;
    }
    return options[index];
}

bool UiEdit_BeginSoftware(const app_params_t *params)
{
    if (params == NULL)
    {
        return false;
    }
    s_base = *params;
    s_draft = *params;
    s_mode = UI_EDIT_SOFTWARE;
    return true;
}

bool UiEdit_BeginHardware(const app_params_t *params)
{
    if (params == NULL)
    {
        return false;
    }
    s_base = *params;
    s_draft = *params;
    s_mode = UI_EDIT_HARDWARE;
    return true;
}

void UiEdit_ApplySoftwareSteps(uint8_t param, int32_t steps)
{
    static const uint16_t trigger_mode_options[] = {
        APP_TRIGGER_MODE_PRESSURE, APP_TRIGGER_MODE_TIMED
    };
#if APP_AXIS_COUNT > 1U
    static const uint16_t weld_count_options[] = {1U, 2U, 3U};
#endif
    app_params_t before;
    int32_t minimum;
    int32_t maximum;

    if (s_mode != UI_EDIT_SOFTWARE || steps == 0)
    {
        return;
    }
    before = s_draft;

    switch ((ui_software_param_t)param)
    {
        case UI_SOFTWARE_TRIGGER_MODE:
            s_draft.trigger_mode = (app_trigger_mode_t)UiEdit_CycleOption(
                trigger_mode_options, 2U, (uint16_t)s_draft.trigger_mode,
                steps);
            break;
        case UI_SOFTWARE_DOWN_SPEED:
            s_draft.down_speed_mm_s = (uint16_t)UiEdit_ClampAdd(
                s_draft.down_speed_mm_s, steps,
                AppParams_GetMinSpeedMmPerS(&s_draft),
                AppParams_GetMaxSpeedMmPerS(&s_draft));
            break;
        case UI_SOFTWARE_UP_SPEED:
            s_draft.up_speed_mm_s = (uint16_t)UiEdit_ClampAdd(
                s_draft.up_speed_mm_s, steps,
                AppParams_GetMinSpeedMmPerS(&s_draft),
                AppParams_GetMaxSpeedMmPerS(&s_draft));
            break;
        case UI_SOFTWARE_BOTTOM_POS:
            minimum = -(int32_t)s_draft.hardware.travel_mm * 10;
            maximum = (int32_t)s_draft.top_pos_mm_x10 - 1;
            s_draft.bottom_pos_mm_x10 = (int16_t)UiEdit_ClampAdd(
                s_draft.bottom_pos_mm_x10, steps, minimum, maximum);
            break;
        case UI_SOFTWARE_TOP_POS:
            minimum = (int32_t)s_draft.bottom_pos_mm_x10 + 1;
            maximum = -(int32_t)(APP_UNITS_TOP_CLEARANCE_MM * 10U);
            s_draft.top_pos_mm_x10 = (int16_t)UiEdit_ClampAdd(
                s_draft.top_pos_mm_x10, steps, minimum, maximum);
            break;
        case UI_SOFTWARE_PRESSURE_DELAY:
            s_draft.delay_ms = (uint16_t)UiEdit_ClampAdd(
                s_draft.delay_ms, (int64_t)steps * 10,
                APP_PARAMS_MIN_TIME_MS, APP_PARAMS_MAX_TIME_MS);
            break;
        case UI_SOFTWARE_PRE_TRIG_DELAY:
            s_draft.pre_trig_ms = (uint16_t)UiEdit_ClampAdd(
                s_draft.pre_trig_ms, (int64_t)steps * 10,
                APP_PARAMS_MIN_TIME_MS, APP_PARAMS_MAX_TIME_MS);
            break;
        case UI_SOFTWARE_TRIG_TIME:
            s_draft.trig_ms = (uint16_t)UiEdit_ClampAdd(
                s_draft.trig_ms, (int64_t)steps * 10,
                APP_PARAMS_MIN_TIME_MS, APP_PARAMS_MAX_TIME_MS);
            break;
        case UI_SOFTWARE_POST_TRIG_DELAY:
            s_draft.post_trig_ms = (uint16_t)UiEdit_ClampAdd(
                s_draft.post_trig_ms, (int64_t)steps * 10,
                APP_PARAMS_MIN_TIME_MS, APP_PARAMS_MAX_TIME_MS);
            break;
#if APP_AXIS_COUNT > 1U
        case UI_SOFTWARE_ROT_ANGLE:
            s_draft.rot_angle_deg = (uint8_t)UiEdit_ClampAdd(
                s_draft.rot_angle_deg, steps,
                APP_PARAMS_MIN_ROT_ANGLE_DEG, APP_PARAMS_MAX_ROT_ANGLE_DEG);
            break;
        case UI_SOFTWARE_WELD_COUNT:
            s_draft.weld_count = (uint8_t)UiEdit_CycleOption(
                weld_count_options, 3U, s_draft.weld_count, steps);
            break;
#endif
        default:
            break;
    }

    if (!AppParams_IsValid(&s_draft))
    {
        s_draft = before;
    }
}

void UiEdit_ApplyHardwareSteps(uint8_t param, int32_t steps)
{
    app_params_t before = s_draft;
    app_hardware_config_t hardware = s_draft.hardware;
    app_params_t candidate;
    const uint16_t *options;
    uint8_t option_count;

    if (s_mode != UI_EDIT_HARDWARE || steps == 0)
    {
        return;
    }

    switch ((ui_hardware_param_t)param)
    {
        case UI_HARDWARE_LEAD:
            options = AppParams_GetLeadOptions(&option_count);
            hardware.lead_mm_x100 = UiEdit_CycleOption(
                options, option_count, hardware.lead_mm_x100, steps);
            break;
        case UI_HARDWARE_TRAVEL:
            hardware.travel_mm = (uint16_t)UiEdit_ClampAdd(
                hardware.travel_mm, steps,
                APP_UNITS_MIN_TRAVEL_MM, APP_UNITS_MAX_TRAVEL_MM);
            break;
        case UI_HARDWARE_STEP_ANGLE:
            options = AppParams_GetStepAngleOptions(&option_count);
            hardware.motor_1.step_angle_deg_x10 = UiEdit_CycleOption(
                options, option_count,
                hardware.motor_1.step_angle_deg_x10, steps);
            break;
        case UI_HARDWARE_MICROSTEP:
            options = AppParams_GetMicrosteppingOptions(&option_count);
            hardware.motor_1.microstepping = UiEdit_CycleOption(
                options, option_count, hardware.motor_1.microstepping, steps);
            break;
#if APP_AXIS_COUNT > 1U
        case UI_HARDWARE_MOTOR2_STEP_ANGLE:
            options = AppParams_GetStepAngleOptions(&option_count);
            hardware.motor_2.step_angle_deg_x10 = UiEdit_CycleOption(
                options, option_count,
                hardware.motor_2.step_angle_deg_x10, steps);
            break;
        case UI_HARDWARE_MOTOR2_MICROSTEP:
            options = AppParams_GetMicrosteppingOptions(&option_count);
            hardware.motor_2.microstepping = UiEdit_CycleOption(
                options, option_count, hardware.motor_2.microstepping, steps);
            break;
#endif
        default:
            return;
    }

    candidate = *AppParams_Get();
    if (AppParams_SetHardwareConfig(&candidate, &hardware))
    {
        s_draft.hardware = hardware;
    }
    else
    {
        s_draft = before;
    }
}

bool UiEdit_SoftwareValid(void)
{
    return s_mode == UI_EDIT_SOFTWARE && AppParams_IsValid(&s_draft);
}

bool UiEdit_HardwareValid(void)
{
    app_params_t candidate;

    if (s_mode != UI_EDIT_HARDWARE)
    {
        return false;
    }
    candidate = *AppParams_Get();
    return AppParams_SetHardwareConfig(&candidate, &s_draft.hardware);
}

bool UiEdit_HardwareDirty(void)
{
    return s_mode == UI_EDIT_HARDWARE &&
           memcmp(&s_draft.hardware, &s_base.hardware,
                  sizeof(s_draft.hardware)) != 0;
}

bool UiEdit_IsHardwareActive(void)
{
    return s_mode == UI_EDIT_HARDWARE;
}

bool UiEdit_CommitSoftware(void)
{
    return s_mode == UI_EDIT_SOFTWARE && AppParams_IsValid(&s_draft) &&
           AppParams_Save(&s_draft);
}

bool UiEdit_CommitHardware(void)
{
    app_params_t candidate;

    if (s_mode != UI_EDIT_HARDWARE)
    {
        return false;
    }
    candidate = *AppParams_Get();
    if (!AppParams_SetHardwareConfig(&candidate, &s_draft.hardware))
    {
        return false;
    }
    return AppParams_Save(&candidate);
}

const app_params_t *UiEdit_GetDraft(void)
{
    return (s_mode == UI_EDIT_NONE) ? NULL : &s_draft;
}

void UiEdit_Reset(void)
{
    memset(&s_base, 0, sizeof(s_base));
    memset(&s_draft, 0, sizeof(s_draft));
    s_mode = UI_EDIT_NONE;
}