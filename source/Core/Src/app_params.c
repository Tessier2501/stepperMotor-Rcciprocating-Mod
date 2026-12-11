#include "app_params.h"
#include "app_platform.h"

#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(app_params_t) == 36U, "app_params_t size");
_Static_assert(offsetof(app_params_t, valid) == 32U,
               "valid marker must be last word");

#define APP_PARAMS_VALID_MARKER 1UL
#define APP_PARAMS_ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

static const uint16_t s_lead_mm_x100_options[] = {200U, 400U, 500U};
static const uint16_t s_step_angle_deg_x10_options[] = {9U, 18U};
static const uint16_t s_microstepping_options[] = {4U, 8U, 16U, 32U};

static app_params_t s_params;

static bool AppParams_OptionAllowed(const uint16_t *options, uint32_t count,
                                    uint16_t value)
{
    for (uint32_t i = 0U; i < count; i++)
    {
        if (options[i] == value)
        {
            return true;
        }
    }
    return false;
}

uint32_t AppParams_GetPulsesPerMm(const app_params_t *params)
{
    return AppUnits_PulsesPerMm(&params->hardware);
}

uint16_t AppParams_GetSafePps(const app_params_t *params)
{
    return (uint16_t)AppUnits_MmPerSecToPps(APP_PARAMS_SAFE_SPEED_MM_S,
                                            AppParams_GetPulsesPerMm(params));
}

uint16_t AppParams_GetMotionStartPps(const app_params_t *params)
{
    return (uint16_t)AppUnits_MmPerSecToPps(
        APP_PARAMS_MOTION_START_SPEED_MM_S, AppParams_GetPulsesPerMm(params));
}

uint32_t AppParams_GetManualStepPulses(const app_params_t *params)
{
    return (uint32_t)AppUnits_CentiMmToPulses(
        (int32_t)APP_PARAMS_MANUAL_STEP_CENTI_MM,
        AppParams_GetPulsesPerMm(params));
}

int32_t AppParams_GetTopLimit(const app_params_t *params)
{
    return AppUnits_TopLimitPulses(AppParams_GetPulsesPerMm(params));
}

int32_t AppParams_GetBottomLimit(const app_params_t *params)
{
    return AppUnits_BottomLimitPulses(AppParams_GetPulsesPerMm(params),
                                      params->hardware.travel_mm);
}

static bool AppParams_FieldsValid(const app_params_t *params)
{
    uint32_t pulses_per_mm;

    if (params == NULL)
    {
        return false;
    }
    if (!AppParams_OptionAllowed(s_lead_mm_x100_options,
                                 APP_PARAMS_ARRAY_COUNT(s_lead_mm_x100_options),
                                 params->hardware.lead_mm_x100) ||
        !AppParams_OptionAllowed(
            s_step_angle_deg_x10_options,
            APP_PARAMS_ARRAY_COUNT(s_step_angle_deg_x10_options),
            params->hardware.step_angle_deg_x10) ||
        !AppParams_OptionAllowed(s_microstepping_options,
                                 APP_PARAMS_ARRAY_COUNT(s_microstepping_options),
                                 params->hardware.microstepping))
    {
        return false;
    }
    if (params->hardware.travel_mm < APP_UNITS_MIN_TRAVEL_MM ||
        params->hardware.travel_mm > APP_UNITS_MAX_TRAVEL_MM)
    {
        return false;
    }
    pulses_per_mm = AppUnits_PulsesPerMm(&params->hardware);
    if (pulses_per_mm == 0U ||
        (uint64_t)params->hardware.travel_mm * pulses_per_mm > INT32_MAX)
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
    if (params->top_pos > AppUnits_TopLimitPulses(pulses_per_mm) ||
        params->bottom_pos < AppUnits_BottomLimitPulses(
                                 pulses_per_mm, params->hardware.travel_mm) ||
        params->bottom_pos >= params->top_pos)
    {
        return false;
    }
    return true;
}

static bool AppParams_SetSoftwareDefaults(app_params_t *params)
{
    uint32_t pulses_per_mm = AppParams_GetPulsesPerMm(params);
    uint16_t speed_pps;

    if (pulses_per_mm == 0U)
    {
        return false;
    }

    speed_pps = (uint16_t)AppUnits_MmPerSecToPps(APP_PARAMS_DEFAULT_SPEED_MM_S,
                                                 pulses_per_mm);
    params->bottom_pos = -(int32_t)((uint64_t)APP_PARAMS_DEFAULT_BOTTOM_MM *
                                    pulses_per_mm);
    params->top_pos = AppUnits_TopLimitPulses(pulses_per_mm);
    params->down_speed_pps = speed_pps;
    params->up_speed_pps = speed_pps;
    params->delay_ms = APP_PARAMS_DEFAULT_DELAY_MS;
    params->pre_trig_ms = APP_PARAMS_DEFAULT_PRE_TRIG_MS;
    params->trig_ms = APP_PARAMS_DEFAULT_TRIG_MS;
    params->post_trig_ms = APP_PARAMS_DEFAULT_POST_TRIG_MS;
    params->trigger_mode = APP_PARAMS_DEFAULT_TRIGGER_MODE;
    if (!AppParams_IsValid(params))
    {
        return false;
    }
    params->valid = APP_PARAMS_VALID_MARKER;
    return true;
}

static void AppParams_SetDefaults(void)
{
    memset(&s_params, 0, sizeof(s_params));
    s_params.hardware.lead_mm_x100 = APP_HARDWARE_DEFAULT_LEAD_MM_X100;
    s_params.hardware.travel_mm = APP_HARDWARE_DEFAULT_TRAVEL_MM;
    s_params.hardware.step_angle_deg_x10 = APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10;
    s_params.hardware.microstepping = APP_HARDWARE_DEFAULT_MICROSTEPPING;
    (void)AppParams_SetSoftwareDefaults(&s_params);
}

void AppParams_Init(void)
{
    if (!PlatformStorage_Load(&s_params) ||
        s_params.valid != APP_PARAMS_VALID_MARKER ||
        !AppParams_FieldsValid(&s_params))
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
    return s_params.valid == APP_PARAMS_VALID_MARKER;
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

    if (params == NULL || hardware == NULL)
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
