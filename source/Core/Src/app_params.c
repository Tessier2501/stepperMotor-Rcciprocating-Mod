#include "app_params.h"
#include "app_platform.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(app_params_t) == 40U, "app_params_t size");
_Static_assert(offsetof(app_params_t, valid) == 36U,
               "valid marker must be last word");

#define APP_PARAMS_VALID_MARKER 1UL

static app_params_t s_params;

uint32_t AppParams_GetPulsesPerMm(const app_params_t *params)
{
    return AppUnits_PulsesPerMm(&params->hardware);
}

int32_t AppParams_GetTopLimit(const app_params_t *params)
{
    return AppUnits_TopLimitPulses(&params->hardware);
}

int32_t AppParams_GetBottomLimit(const app_params_t *params)
{
    return AppUnits_BottomLimitPulses(&params->hardware);
}

static bool AppParams_FieldsValid(const app_params_t *params)
{
    if (params == NULL)
    {
        return false;
    }
    if (!AppUnits_MotorConfigValid(&params->hardware))
    {
        return false;
    }
    if (params->trigger_mode != APP_TRIGGER_MODE_PRESSURE &&
        params->trigger_mode != APP_TRIGGER_MODE_TIMED)
    {
        return false;
    }
    if (params->delay_ms < APP_PARAMS_MIN_TIME_MS ||
        params->delay_ms > APP_PARAMS_MAX_TIME_MS ||
        params->pre_trig_ms < APP_PARAMS_MIN_TIME_MS ||
        params->pre_trig_ms > APP_PARAMS_MAX_TIME_MS ||
        params->trig_ms < APP_PARAMS_MIN_TIME_MS ||
        params->trig_ms > APP_PARAMS_MAX_TIME_MS ||
        params->post_trig_ms < APP_PARAMS_MIN_TIME_MS ||
        params->post_trig_ms > APP_PARAMS_MAX_TIME_MS)
    {
        return false;
    }
    if (params->up_speed_pps < APP_PARAMS_MIN_SPEED_PPS ||
        params->up_speed_pps > APP_PARAMS_MAX_SPEED_PPS ||
        params->down_speed_pps < APP_PARAMS_MIN_SPEED_PPS ||
        params->down_speed_pps > APP_PARAMS_MAX_SPEED_PPS)
    {
        return false;
    }
    if (params->top_pos > AppParams_GetTopLimit(params) ||
        params->bottom_pos < AppParams_GetBottomLimit(params) ||
        params->bottom_pos >= params->top_pos)
    {
        return false;
    }
    return true;
}

static bool AppParams_SetSoftwareDefaults(app_params_t *params)
{
    uint32_t pulses_per_mm = AppParams_GetPulsesPerMm(params);
    uint16_t bottom_mm = APP_UNITS_DEFAULT_BOTTOM_MM;

    if (pulses_per_mm == 0U)
    {
        return false;
    }
    if (bottom_mm > params->hardware.travel_mm)
    {
        bottom_mm = params->hardware.travel_mm;
    }

    params->bottom_pos = -AppUnits_CentiMmToPulses((int32_t)bottom_mm * 100,
                                                   pulses_per_mm);
    params->top_pos = -AppUnits_CentiMmToPulses(
        (int32_t)APP_UNITS_DEFAULT_TOP_MM * 100, pulses_per_mm);
    params->down_speed_pps = APP_PARAMS_DEFAULT_SPEED_PPS;
    params->up_speed_pps = APP_PARAMS_DEFAULT_SPEED_PPS;
    params->delay_ms = APP_PARAMS_DEFAULT_DELAY_MS;
    params->pre_trig_ms = APP_PARAMS_DEFAULT_PRE_TRIG_MS;
    params->trig_ms = APP_PARAMS_DEFAULT_TRIG_MS;
    params->post_trig_ms = APP_PARAMS_DEFAULT_POST_TRIG_MS;
    params->trigger_mode = APP_PARAMS_DEFAULT_TRIGGER_MODE;
    params->valid = APP_PARAMS_VALID_MARKER;
    return AppParams_IsValid(params);
}

static void AppParams_SetDefaults(void)
{
    memset(&s_params, 0, sizeof(s_params));
    s_params.hardware.lead_mm_x100 = APP_HARDWARE_DEFAULT_LEAD_MM_X100;
    s_params.hardware.travel_mm = APP_HARDWARE_DEFAULT_TRAVEL_MM;
    s_params.hardware.step_angle_deg_x10 = APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10;
    s_params.hardware.microstepping = APP_HARDWARE_DEFAULT_MICROSTEPPING;
    s_params.hardware.gear_ratio_x100 = APP_HARDWARE_DEFAULT_GEAR_RATIO_X100;
    (void)AppParams_SetSoftwareDefaults(&s_params);
}

void AppParams_Init(void)
{
    app_params_t stored;

    if (PlatformStorage_Load(&stored) &&
        stored.valid == APP_PARAMS_VALID_MARKER &&
        AppParams_FieldsValid(&stored))
    {
        s_params = stored;
    }
    else
    {
        AppParams_SetDefaults();
    }
}

const app_params_t *AppParams_Get(void)
{
    return &s_params;
}

bool AppParams_IsUsable(void)
{
    return s_params.valid == APP_PARAMS_VALID_MARKER && AppParams_IsValid(&s_params);
}

bool AppParams_IsValid(const app_params_t *params)
{
    return AppParams_FieldsValid(params);
}

bool AppParams_Save(const app_params_t *params)
{
    app_params_t saved;

    if (!AppParams_IsValid(params))
    {
        return false;
    }

    saved = *params;
    saved.valid = APP_PARAMS_VALID_MARKER;

    if (!PlatformStorage_Save(&saved))
    {
        return false;
    }

    s_params = saved;
    return true;
}

bool AppParams_SetHardwareConfig(app_params_t *params,
                                 const app_motor_config_t *hardware)
{
    app_params_t candidate;

    if (params == NULL || hardware == NULL ||
        !AppUnits_MotorConfigValid(hardware))
    {
        return false;
    }

    candidate = *params;
    candidate.hardware = *hardware;
    if (!AppParams_SetSoftwareDefaults(&candidate))
    {
        return false;
    }

    *params = candidate;
    return true;
}

bool AppParams_SetHiddenTimings(app_params_t *params, uint16_t pre_trig_ms,
                                uint16_t post_trig_ms)
{
    if (pre_trig_ms < APP_PARAMS_MIN_TIME_MS ||
        pre_trig_ms > APP_PARAMS_MAX_TIME_MS ||
        post_trig_ms < APP_PARAMS_MIN_TIME_MS ||
        post_trig_ms > APP_PARAMS_MAX_TIME_MS)
    {
        return false;
    }

    params->pre_trig_ms = pre_trig_ms;
    params->post_trig_ms = post_trig_ms;
    return true;
}

uint16_t AppParams_GetPreTrigMs(const app_params_t *params)
{
    return params->pre_trig_ms;
}

uint16_t AppParams_GetPostTrigMs(const app_params_t *params)
{
    return params->post_trig_ms;
}
