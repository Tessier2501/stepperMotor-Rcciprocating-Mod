#include "app_params.h"
#include "app_platform.h"

#include <stddef.h>
#include <string.h>

#if APP_AXIS_COUNT > 1U
#define APP_PARAMS_VALID_MARKER 0x32524344UL
_Static_assert(sizeof(app_params_t) == 36U, "app_params_t size");
_Static_assert(offsetof(app_params_t, valid) == 32U,
               "format marker must be last word");
#else
#define APP_PARAMS_VALID_MARKER 0x32524353UL
_Static_assert(sizeof(app_params_t) == 32U, "app_params_t size");
_Static_assert(offsetof(app_params_t, valid) == 28U,
               "format marker must be last word");
#endif

#define APP_PARAMS_ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

static const uint16_t s_lead_mm_x100_options[] = {200U, 400U, 500U, 600U};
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

const uint16_t *AppParams_GetLeadOptions(uint8_t *count)
{
    *count = (uint8_t)APP_PARAMS_ARRAY_COUNT(s_lead_mm_x100_options);
    return s_lead_mm_x100_options;
}

const uint16_t *AppParams_GetStepAngleOptions(uint8_t *count)
{
    *count = (uint8_t)APP_PARAMS_ARRAY_COUNT(s_step_angle_deg_x10_options);
    return s_step_angle_deg_x10_options;
}

const uint16_t *AppParams_GetMicrosteppingOptions(uint8_t *count)
{
    *count = (uint8_t)APP_PARAMS_ARRAY_COUNT(s_microstepping_options);
    return s_microstepping_options;
}

static uint16_t AppParams_GetSpeedPps(const app_params_t *params,
                                      uint16_t speed_mm_s)
{
    return (uint16_t)AppUnits_MmPerSecToPps(
        &params->hardware.motor_1, params->hardware.lead_mm_x100, speed_mm_s);
}

uint16_t AppParams_GetSafePps(const app_params_t *params)
{
    return AppParams_GetSpeedPps(params, APP_PARAMS_SAFE_SPEED_MM_S);
}

uint16_t AppParams_GetMotionStartPps(const app_params_t *params)
{
    return AppParams_GetSpeedPps(params, APP_PARAMS_MOTION_START_SPEED_MM_S);
}

uint32_t AppParams_GetManualStepPulses(const app_params_t *params)
{
    int32_t pulses = AppUnits_MmX10ToPulses(
        &params->hardware.motor_1, params->hardware.lead_mm_x100, 1);
    return (pulses < 0) ? 0U : (uint32_t)pulses;
}

uint16_t AppParams_GetMinSpeedMmPerS(const app_params_t *params)
{
    uint32_t pulses_per_rev = AppUnits_PulsesPerRev(&params->hardware.motor_1);
    uint32_t denominator;
    uint32_t numerator;

    if (pulses_per_rev == 0U)
    {
        return 0U;
    }
    denominator = pulses_per_rev * 100U;
    numerator = APP_PARAMS_MIN_SPEED_PPS * params->hardware.lead_mm_x100;
    return (uint16_t)((numerator + denominator - 1U) / denominator);
}

uint16_t AppParams_GetMaxSpeedMmPerS(const app_params_t *params)
{
    uint32_t pulses_per_rev = AppUnits_PulsesPerRev(&params->hardware.motor_1);
    uint32_t denominator;
    uint32_t numerator;

    if (pulses_per_rev == 0U)
    {
        return 0U;
    }
    denominator = pulses_per_rev * 100U;
    numerator = APP_PARAMS_MAX_SPEED_PPS * params->hardware.lead_mm_x100;
    return (uint16_t)(numerator / denominator);
}

int32_t AppParams_GetTopLimitPulses(const app_params_t *params)
{
    return AppUnits_MmX10ToPulses(&params->hardware.motor_1,
                                  params->hardware.lead_mm_x100,
                                  -(int32_t)(APP_UNITS_TOP_CLEARANCE_MM * 10U));
}

int32_t AppParams_GetBottomLimitPulses(const app_params_t *params)
{
    return AppUnits_MmX10ToPulses(&params->hardware.motor_1,
                                  params->hardware.lead_mm_x100,
                                  -(int32_t)params->hardware.travel_mm * 10);
}

static bool AppParams_FieldsValid(const app_params_t *params)
{
    int32_t travel_mm_x10;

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
            params->hardware.motor_1.step_angle_deg_x10) ||
        !AppParams_OptionAllowed(s_microstepping_options,
                                 APP_PARAMS_ARRAY_COUNT(s_microstepping_options),
                                 params->hardware.motor_1.microstepping))
    {
        return false;
    }
    if (params->hardware.travel_mm < APP_UNITS_MIN_TRAVEL_MM ||
        params->hardware.travel_mm > APP_UNITS_MAX_TRAVEL_MM)
    {
        return false;
    }
    if (AppUnits_PulsesPerRev(&params->hardware.motor_1) == 0U)
    {
        return false;
    }
#if APP_AXIS_COUNT > 1U
    if (!AppParams_OptionAllowed(
            s_step_angle_deg_x10_options,
            APP_PARAMS_ARRAY_COUNT(s_step_angle_deg_x10_options),
            params->hardware.motor_2.step_angle_deg_x10) ||
        !AppParams_OptionAllowed(s_microstepping_options,
                                 APP_PARAMS_ARRAY_COUNT(s_microstepping_options),
                                 params->hardware.motor_2.microstepping) ||
        AppUnits_PulsesPerRev(&params->hardware.motor_2) == 0U)
    {
        return false;
    }
    if (params->rot_angle_deg < APP_PARAMS_MIN_ROT_ANGLE_DEG ||
        params->rot_angle_deg > APP_PARAMS_MAX_ROT_ANGLE_DEG ||
        params->weld_count < APP_PARAMS_MIN_WELD_COUNT ||
        params->weld_count > APP_PARAMS_MAX_WELD_COUNT)
    {
        return false;
    }
#endif
    travel_mm_x10 = (int32_t)params->hardware.travel_mm * 10;
    if (params->top_pos_mm_x10 > -(int32_t)(APP_UNITS_TOP_CLEARANCE_MM * 10U) ||
        params->bottom_pos_mm_x10 < -travel_mm_x10 ||
        params->bottom_pos_mm_x10 >= params->top_pos_mm_x10)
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
    if (params->down_speed_mm_s < AppParams_GetMinSpeedMmPerS(params) ||
        params->down_speed_mm_s > AppParams_GetMaxSpeedMmPerS(params) ||
        params->up_speed_mm_s < AppParams_GetMinSpeedMmPerS(params) ||
        params->up_speed_mm_s > AppParams_GetMaxSpeedMmPerS(params))
    {
        return false;
    }
    return true;
}

static bool AppParams_SetSoftwareDefaults(app_params_t *params)
{
    params->bottom_pos_mm_x10 = APP_PARAMS_DEFAULT_BOTTOM_MM_X10;
    params->top_pos_mm_x10 = APP_PARAMS_DEFAULT_TOP_MM_X10;
    params->down_speed_mm_s = APP_PARAMS_DEFAULT_SPEED_MM_S;
    params->up_speed_mm_s = APP_PARAMS_DEFAULT_SPEED_MM_S;
    params->delay_ms = APP_PARAMS_DEFAULT_DELAY_MS;
    params->pre_trig_ms = APP_PARAMS_DEFAULT_PRE_TRIG_MS;
    params->trig_ms = APP_PARAMS_DEFAULT_TRIG_MS;
    params->post_trig_ms = APP_PARAMS_DEFAULT_POST_TRIG_MS;
#if APP_AXIS_COUNT > 1U
    params->rot_angle_deg = APP_PARAMS_DEFAULT_ROT_ANGLE_DEG;
    params->weld_count = APP_PARAMS_DEFAULT_WELD_COUNT;
#endif
    params->trigger_mode = (uint8_t)APP_PARAMS_DEFAULT_TRIGGER_MODE;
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
    s_params.hardware.motor_1.step_angle_deg_x10 =
        APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10;
    s_params.hardware.motor_1.microstepping =
        APP_HARDWARE_DEFAULT_MICROSTEPPING;
#if APP_AXIS_COUNT > 1U
    s_params.hardware.motor_2.step_angle_deg_x10 =
        APP_HARDWARE_DEFAULT_STEP_ANGLE_DEG_X10;
    s_params.hardware.motor_2.microstepping =
        APP_HARDWARE_DEFAULT_MOTOR2_MICROSTEPPING;
#endif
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
                                 const app_hardware_config_t *hardware)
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