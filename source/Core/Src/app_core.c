#include "app_core.h"
#include "app_motion.h"
#include "app_params.h"
#include "app_platform.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define APP_BUTTON_DEBOUNCE_MS            20U
#define APP_UP_DOWN_LONG_PRESS_MS         1000U
#define APP_WELDER_TRIGGER_COOLDOWN_MS    500U
#define APP_MOVE_TIMEOUT_MARGIN_MS        1000U
#define APP_HOME_SEARCH_MARGIN_MM         2U
#define APP_HOME_RELEASE_MAX_MM_X10       15U
#define APP_HOME_RELEASE_EXTRA_MM_X10     5U

#if APP_AXIS_COUNT > 1U
#define APP_ROT_SAFE_SPEED_DEGPS          90U
#define APP_ROT_SPEED_DEGPS               150U
#define APP_ROT_HOME_RELEASE_DEG          10U
#define APP_ROT_SEARCH_MAX_DEG            390U
#endif

typedef enum
{
    APP_HOME_RELEASE = 0,
    APP_HOME_RELEASE_EXTRA,
    APP_HOME_SEARCH,
    APP_HOME_MOVE_TO_TOP
} app_home_phase_t;

#if APP_AXIS_COUNT > 1U
typedef enum
{
    APP_ROT_HOME_RELEASE_INITIAL = 0,
    APP_ROT_HOME_RELEASE_SETTLE,
    APP_ROT_HOME_SEARCH_CW,
    APP_ROT_HOME_SEARCH_CCW,
    APP_ROT_HOME_MOVE_MIDPOINT
} app_rot_home_phase_t;
#endif

typedef struct
{
    bool raw;
    bool stable;
    bool was_stable;
    bool long_fired;
    uint32_t changed_ms;
    uint32_t press_ms;
} app_button_t;

static app_state_t s_state;
static bool s_homed[APP_AXIS_COUNT];
static uint16_t s_vbus_mv;

static app_button_t s_up;
static app_button_t s_down;
static app_button_t s_ok;
static app_button_t s_limit;
#if APP_AXIS_COUNT > 1U
static app_button_t s_rotation_limit;
#endif
static app_button_t s_trigger;

static app_home_phase_t s_home_phase;
static uint32_t s_home_phase_start_ms;
static uint32_t s_home_phase_timeout_ms;
static uint16_t s_home_speed_pps;
static uint32_t s_home_release_max_p;
static uint32_t s_home_release_extra_p;
static uint32_t s_home_search_max_p;

#if APP_AXIS_COUNT > 1U
static bool s_homing_rotation;
static app_rot_home_phase_t s_rot_home_phase;
static uint32_t s_rot_phase_start_ms;
static uint32_t s_rot_phase_timeout_ms;
static uint32_t s_rot_release_max_p;
static uint32_t s_rot_search_max_p;
static uint16_t s_rot_home_speed_pps;
static int32_t s_rot_p1;
static int32_t s_rot_mid_p;
static bool s_rot_ccw_released;
#endif

static app_weld_phase_t s_weld_phase;
static uint32_t s_weld_phase_start_ms;
static uint32_t s_move_timeout_ms;
static uint32_t s_weld_wait_until_ms;
static uint32_t s_last_weld_trigger_ms;
static uint32_t s_vbus_sample_ms;
static uint8_t s_vbus_abnormal_samples;
static uint8_t s_vbus_normal_samples;
static app_voltage_condition_t s_voltage_condition;
static bool s_weld_committed;
static app_alarm_action_t s_alarm_action;
#if APP_AXIS_COUNT > 1U
static uint8_t s_welds_done;
static bool s_welds_rotation_for_next;
static bool s_weld_job_aborting;
#endif

static bool App_VoltageAlarmActive(void)
{
    return s_voltage_condition != APP_VOLTAGE_NONE;
}

static uint32_t App_MoveTimeoutMs(uint32_t pulses, uint16_t speed_pps)
{
    if (speed_pps == 0U)
    {
        return APP_MOVE_TIMEOUT_MARGIN_MS;
    }
    return (pulses * 1000U + speed_pps - 1U) / speed_pps +
           APP_MOVE_TIMEOUT_MARGIN_MS;
}

static uint32_t App_DistancePulses(int32_t target)
{
    int64_t delta = (int64_t)target - (int64_t)AppMotion_GetPosition(APP_AXIS_TRANSLATION);

    if (delta < 0)
    {
        delta = -delta;
    }
    return (uint32_t)delta;
}

static int32_t App_PositionPulses(const app_params_t *params,
                                  int16_t position_mm_x10)
{
    return AppUnits_MmX10ToPulses(&params->hardware.motor_1,
                                  params->hardware.lead_mm_x100,
                                  position_mm_x10);
}

static uint16_t App_SpeedPps(const app_params_t *params, uint16_t speed_mm_s)
{
    return (uint16_t)AppUnits_MmPerSecToPps(
        &params->hardware.motor_1, params->hardware.lead_mm_x100, speed_mm_s);
}

static void App_ButtonInit(app_button_t *button, bool raw, uint32_t now)
{
    button->raw = raw;
    button->stable = raw;
    button->was_stable = raw;
    button->long_fired = false;
    button->changed_ms = now;
    button->press_ms = raw ? now : 0U;
}

static void App_ButtonUpdate(app_button_t *button, bool raw, uint32_t now)
{
    if (raw != button->raw)
    {
        button->raw = raw;
        button->changed_ms = now;
        if (raw)
        {
            button->press_ms = now;
        }
    }

    if (raw != button->stable &&
        (uint32_t)(now - button->changed_ms) >= APP_BUTTON_DEBOUNCE_MS)
    {
        button->stable = raw;
        if (raw)
        {
            button->press_ms = now;
            button->long_fired = false;
        }
    }
}

static bool App_ButtonPressed(const app_button_t *button)
{
    return button->stable && !button->was_stable;
}

static bool App_ButtonReleased(const app_button_t *button)
{
    return !button->stable && button->was_stable;
}

static uint32_t App_ButtonHeldMs(const app_button_t *button, uint32_t now)
{
    if (!button->stable)
    {
        return 0U;
    }
    return (uint32_t)(now - button->press_ms);
}

static void App_UpdateInputs(uint32_t now, const app_input_t *input)
{
    App_ButtonUpdate(&s_up, input->up_pressed, now);
    App_ButtonUpdate(&s_down, input->down_pressed, now);
    App_ButtonUpdate(&s_ok, input->ok_pressed, now);
    App_ButtonUpdate(&s_limit, input->limit_active, now);
#if APP_AXIS_COUNT > 1U
    App_ButtonUpdate(&s_rotation_limit, input->rotation_limit_active, now);
#endif
    App_ButtonUpdate(&s_trigger, input->trigger_pressed, now);
}

static void App_UpdateHistory(void)
{
    s_up.was_stable = s_up.stable;
    s_down.was_stable = s_down.stable;
    s_ok.was_stable = s_ok.stable;
    s_limit.was_stable = s_limit.stable;
#if APP_AXIS_COUNT > 1U
    s_rotation_limit.was_stable = s_rotation_limit.stable;
#endif
    s_trigger.was_stable = s_trigger.stable;
}

static bool App_AnyButtonPressed(void)
{
    return App_ButtonPressed(&s_up) ||
           App_ButtonPressed(&s_down) ||
           App_ButtonPressed(&s_ok);
}

static bool App_LimitActive(void)
{
    return s_limit.stable;
}

static bool App_AllHomed(void)
{
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        if (!s_homed[i])
        {
            return false;
        }
    }
    return true;
}

#if APP_AXIS_COUNT > 1U
static bool App_RotationLimitActive(void)
{
    return s_rotation_limit.stable;
}
#endif

static void App_DisableMotionBounds(void)
{
    (void)AppMotion_SetBounds(APP_AXIS_TRANSLATION, false, 0, 0);
}

static bool App_EnableMotionBounds(void)
{
    const app_params_t *params = AppParams_Get();

    if (!AppParams_IsUsable())
    {
        return false;
    }

    return AppMotion_SetBounds(APP_AXIS_TRANSLATION, true,
                               AppParams_GetBottomLimitPulses(params),
                               AppParams_GetTopLimitPulses(params));
}

static void App_EnterHomingFault(void)
{
    AppMotion_StopAll();
#if APP_AXIS_COUNT > 1U
    s_homing_rotation = false;
#endif
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    s_state = APP_STATE_HOMING_FAULT;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
#if APP_AXIS_COUNT > 1U
    s_weld_job_aborting = false;
    s_welds_rotation_for_next = false;
#endif
}

static void App_FailHoming(void)
{
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        s_homed[i] = false;
    }
    App_EnterHomingFault();
}

static void App_EnterVoltageFaultHold(void)
{
    AppMotion_StopAll();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    s_state = APP_STATE_VOLTAGE_FAULT;
    s_weld_phase = APP_WELD_NONE;
    s_alarm_action = APP_ALARM_ACTION_HOLD;
}

static void App_EnterReady(void)
{
    if (!App_AllHomed())
    {
        App_FailHoming();
        return;
    }
    if (App_VoltageAlarmActive())
    {
        App_EnterVoltageFaultHold();
        return;
    }
    AppMotion_StopAll();
    PlatformOc_Set(false);
    if (!App_EnableMotionBounds())
    {
        App_FailHoming();
        return;
    }
    s_state = APP_STATE_READY;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
#if APP_AXIS_COUNT > 1U
    s_weld_job_aborting = false;
    s_welds_rotation_for_next = false;
#endif
}

static void App_ExitHomingFault(void)
{
    AppMotion_StopAll();
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        s_homed[i] = false;
    }
    PlatformOc_Set(false);
    s_weld_phase = APP_WELD_NONE;
    App_DisableMotionBounds();
    s_state = APP_STATE_MANUAL;
}

static void App_StartHoming(uint32_t now)
{
    const app_params_t *params = AppParams_Get();

    AppMotion_StopAll();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        s_homed[i] = false;
    }
#if APP_AXIS_COUNT > 1U
    s_homing_rotation = false;
#endif
    s_state = APP_STATE_HOMING;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = App_VoltageAlarmActive()
                           ? APP_ALARM_ACTION_HOMING
                           : APP_ALARM_ACTION_NONE;
    s_home_phase_start_ms = now;

    s_home_speed_pps = AppParams_GetSafePps(params);
    s_home_release_max_p = (uint32_t)AppUnits_MmX10ToPulses(
        &params->hardware.motor_1, params->hardware.lead_mm_x100,
        (int32_t)APP_HOME_RELEASE_MAX_MM_X10);
    s_home_release_extra_p = (uint32_t)AppUnits_MmX10ToPulses(
        &params->hardware.motor_1, params->hardware.lead_mm_x100,
        (int32_t)APP_HOME_RELEASE_EXTRA_MM_X10);
    s_home_search_max_p = AppUnits_TravelPulses(
        &params->hardware.motor_1, params->hardware.lead_mm_x100,
        (uint16_t)(params->hardware.travel_mm + APP_HOME_SEARCH_MARGIN_MM));

    if (s_home_speed_pps == 0U)
    {
        App_FailHoming();
        return;
    }

    if (App_LimitActive())
    {
        s_home_phase = APP_HOME_RELEASE;
        s_home_phase_timeout_ms =
            App_MoveTimeoutMs(s_home_release_max_p, s_home_speed_pps);
        if (!AppMotion_StartJog(APP_AXIS_TRANSLATION, APP_MOTION_DIR_NEGATIVE,
                             s_home_speed_pps))
        {
            App_FailHoming();
        }
    }
    else
    {
        s_home_phase = APP_HOME_SEARCH;
        s_home_phase_timeout_ms =
            App_MoveTimeoutMs(s_home_search_max_p, s_home_speed_pps);
        if (!AppMotion_StartJog(APP_AXIS_TRANSLATION, APP_MOTION_DIR_POSITIVE,
                             s_home_speed_pps))
        {
            App_FailHoming();
        }
    }
}

#if APP_AXIS_COUNT > 1U
static bool App_StartRotationCwSearch(uint32_t now)
{
    AppMotion_Stop(APP_AXIS_ROTATION);
    AppMotion_SetPosition(APP_AXIS_ROTATION, 0);
    s_rot_home_phase = APP_ROT_HOME_SEARCH_CW;
    s_rot_phase_start_ms = now;
    s_rot_phase_timeout_ms =
        App_MoveTimeoutMs(s_rot_search_max_p, s_rot_home_speed_pps);
    return AppMotion_StartJog(APP_AXIS_ROTATION, APP_MOTION_DIR_NEGATIVE,
                              s_rot_home_speed_pps);
}

static void App_StartRotationHoming(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    const app_motor_config_t *motor = &params->hardware.motor_2;
    int32_t release_p = AppUnits_DegToPulses(motor, APP_ROT_HOME_RELEASE_DEG);
    int32_t search_p = AppUnits_DegToPulses(motor, APP_ROT_SEARCH_MAX_DEG);
    uint32_t safe_pps =
        AppUnits_DegPerSecToPps(motor, APP_ROT_SAFE_SPEED_DEGPS);

    if (!AppParams_IsUsable() || safe_pps == 0U ||
        safe_pps > APP_MOTION_MAX_SPEED_PPS || release_p == 0 ||
        search_p <= 0)
    {
        App_FailHoming();
        return;
    }
    if (release_p < 0)
    {
        release_p = -release_p;
    }

    s_homing_rotation = true;
    s_rot_release_max_p = (uint32_t)release_p;
    s_rot_search_max_p = (uint32_t)search_p;
    s_rot_home_speed_pps = (uint16_t)safe_pps;
    s_rot_ccw_released = false;

    if (App_RotationLimitActive())
    {
        s_rot_home_phase = APP_ROT_HOME_RELEASE_INITIAL;
        s_rot_phase_start_ms = now;
        s_rot_phase_timeout_ms =
            App_MoveTimeoutMs(s_rot_release_max_p, s_rot_home_speed_pps);
        if (!AppMotion_StartRelative(APP_AXIS_ROTATION,
                                     APP_MOTION_DIR_POSITIVE,
                                     s_rot_release_max_p,
                                     s_rot_home_speed_pps,
                                     s_rot_home_speed_pps))
        {
            App_FailHoming();
        }
    }
    else if (!App_StartRotationCwSearch(now))
    {
        App_FailHoming();
    }
}

static void App_ProcessRotationHoming(uint32_t now)
{
    switch (s_rot_home_phase)
    {
        case APP_ROT_HOME_RELEASE_INITIAL:
            if (AppMotion_IsMoving(APP_AXIS_ROTATION))
            {
                if ((uint32_t)(now - s_rot_phase_start_ms) >=
                    s_rot_phase_timeout_ms)
                {
                    App_FailHoming();
                }
                break;
            }
            if (!AppMotion_TakeDone(APP_AXIS_ROTATION))
            {
                App_FailHoming();
                break;
            }
            if (!App_RotationLimitActive())
            {
                if (!App_StartRotationCwSearch(now))
                {
                    App_FailHoming();
                }
            }
            else
            {
                s_rot_home_phase = APP_ROT_HOME_RELEASE_SETTLE;
                s_rot_phase_start_ms = now;
            }
            break;

        case APP_ROT_HOME_RELEASE_SETTLE:
            if (!App_RotationLimitActive())
            {
                if (!App_StartRotationCwSearch(now))
                {
                    App_FailHoming();
                }
            }
            else if ((uint32_t)(now - s_rot_phase_start_ms) >=
                     APP_BUTTON_DEBOUNCE_MS)
            {
                App_FailHoming();
            }
            break;

        case APP_ROT_HOME_SEARCH_CW:
            if (App_RotationLimitActive())
            {
                AppMotion_Stop(APP_AXIS_ROTATION);
                s_rot_p1 = AppMotion_GetPosition(APP_AXIS_ROTATION);
                s_rot_ccw_released = false;
                s_rot_home_phase = APP_ROT_HOME_SEARCH_CCW;
                s_rot_phase_start_ms = now;
                s_rot_phase_timeout_ms =
                    App_MoveTimeoutMs(s_rot_search_max_p,
                                      s_rot_home_speed_pps);
                if (!AppMotion_StartJog(APP_AXIS_ROTATION,
                                        APP_MOTION_DIR_POSITIVE,
                                        s_rot_home_speed_pps))
                {
                    App_FailHoming();
                }
            }
            else if (AppMotion_GetPulseCount(APP_AXIS_ROTATION) >=
                         s_rot_search_max_p ||
                     (uint32_t)(now - s_rot_phase_start_ms) >=
                         s_rot_phase_timeout_ms ||
                     !AppMotion_IsMoving(APP_AXIS_ROTATION))
            {
                App_FailHoming();
            }
            break;

        case APP_ROT_HOME_SEARCH_CCW:
            if (!s_rot_ccw_released)
            {
                if (!App_RotationLimitActive())
                {
                    s_rot_ccw_released = true;
                }
                else if (AppMotion_GetPulseCount(APP_AXIS_ROTATION) >=
                             s_rot_release_max_p ||
                         (uint32_t)(now - s_rot_phase_start_ms) >=
                             s_rot_phase_timeout_ms ||
                         !AppMotion_IsMoving(APP_AXIS_ROTATION))
                {
                    App_FailHoming();
                    break;
                }
            }

            if (s_rot_ccw_released)
            {
                if (App_RotationLimitActive())
                {
                    int32_t p2;
                    int32_t ppr;
                    int32_t searched;
                    int32_t wrapped;
                    int32_t target;
                    int32_t distance;
                    uint32_t midpoint_distance;

                    AppMotion_Stop(APP_AXIS_ROTATION);
                    p2 = AppMotion_GetPosition(APP_AXIS_ROTATION);
                    ppr = (int32_t)AppUnits_PulsesPerRev(
                        &AppParams_Get()->hardware.motor_2);
                    searched = p2 - s_rot_p1;
                    if (ppr <= 0 || searched <= 0)
                    {
                        App_FailHoming();
                        break;
                    }
                    wrapped = searched;
                    while (wrapped >= ppr)
                    {
                        wrapped -= ppr;
                    }
                    if (wrapped > ppr / 2)
                    {
                        wrapped -= ppr;
                    }
                    s_rot_mid_p = s_rot_p1 + (wrapped / 2);
                    target = s_rot_mid_p;
                    distance = p2 - target;
                    if (distance > ppr / 2)
                    {
                        target += ppr;
                    }
                    else if (distance < -(ppr / 2))
                    {
                        target -= ppr;
                    }
                    s_rot_mid_p = target;
                    distance = p2 - target;
                    midpoint_distance = (uint32_t)((distance < 0) ? -distance
                                                                   : distance);
                    s_rot_phase_timeout_ms = App_MoveTimeoutMs(
                        midpoint_distance, s_rot_home_speed_pps);
                    if (!AppMotion_StartMoveTo(
                            APP_AXIS_ROTATION, s_rot_mid_p,
                            s_rot_home_speed_pps,
                            s_rot_home_speed_pps))
                    {
                        App_FailHoming();
                        break;
                    }
                    s_rot_home_phase = APP_ROT_HOME_MOVE_MIDPOINT;
                    s_rot_phase_start_ms = now;
                    break;
                }
            }

            if (AppMotion_GetPulseCount(APP_AXIS_ROTATION) >=
                    s_rot_search_max_p ||
                (uint32_t)(now - s_rot_phase_start_ms) >=
                    s_rot_phase_timeout_ms ||
                !AppMotion_IsMoving(APP_AXIS_ROTATION))
            {
                App_FailHoming();
            }
            break;

        case APP_ROT_HOME_MOVE_MIDPOINT:
            if (AppMotion_IsMoving(APP_AXIS_ROTATION))
            {
                if ((uint32_t)(now - s_rot_phase_start_ms) >=
                    s_rot_phase_timeout_ms)
                {
                    App_FailHoming();
                }
                break;
            }
            if (!AppMotion_TakeDone(APP_AXIS_ROTATION))
            {
                App_FailHoming();
                break;
            }
            AppMotion_SetPosition(APP_AXIS_ROTATION, 0);
            s_homed[APP_AXIS_ROTATION] = true;
            App_EnterReady();
            break;

        default:
            App_FailHoming();
            break;
    }
}
#endif

static void App_ProcessHoming(uint32_t now)
{
#if APP_AXIS_COUNT > 1U
    if (s_homing_rotation)
    {
        App_ProcessRotationHoming(now);
        return;
    }
#endif
    switch (s_home_phase)
    {
        case APP_HOME_RELEASE:
            if (App_LimitActive())
            {
                if (AppMotion_GetPulseCount(APP_AXIS_TRANSLATION) >= s_home_release_max_p ||
                    (uint32_t)(now - s_home_phase_start_ms) >=
                        s_home_phase_timeout_ms ||
                    !AppMotion_IsMoving(APP_AXIS_TRANSLATION))
                {
                    App_FailHoming();
                }
            }
            else
            {
                AppMotion_StopAll();
                if (!AppMotion_StartRelative(APP_AXIS_TRANSLATION,
                                             APP_MOTION_DIR_NEGATIVE,
                                             s_home_release_extra_p,
                                             s_home_speed_pps,
                                             s_home_speed_pps))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_RELEASE_EXTRA;
                s_home_phase_start_ms = now;
                s_home_phase_timeout_ms =
                    App_MoveTimeoutMs(s_home_release_extra_p,
                                      s_home_speed_pps);
            }
            break;

        case APP_HOME_RELEASE_EXTRA:
            if (AppMotion_IsMoving(APP_AXIS_TRANSLATION))
            {
                if ((uint32_t)(now - s_home_phase_start_ms) >=
                    s_home_phase_timeout_ms)
                {
                    App_FailHoming();
                }
                break;
            }
            if (AppMotion_TakeDone(APP_AXIS_TRANSLATION))
            {
                if (!AppMotion_StartJog(APP_AXIS_TRANSLATION,
                                        APP_MOTION_DIR_POSITIVE,
                                        s_home_speed_pps))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_SEARCH;
                s_home_phase_start_ms = now;
                s_home_phase_timeout_ms =
                    App_MoveTimeoutMs(s_home_search_max_p,
                                      s_home_speed_pps);
            }
            else
            {
                App_FailHoming();
            }
            break;

        case APP_HOME_SEARCH:
            if (App_LimitActive())
            {
                const app_params_t *params = AppParams_Get();
                int32_t top_p = App_PositionPulses(params, params->top_pos_mm_x10);
                uint32_t top_distance =
                    (uint32_t)(-(int64_t)top_p);

                AppMotion_StopAll();
                AppMotion_SetPosition(APP_AXIS_TRANSLATION, 0);
                if (!AppParams_IsUsable() ||
                    !AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, top_p,
                                           s_home_speed_pps,
                                           s_home_speed_pps))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_MOVE_TO_TOP;
                s_home_phase_start_ms = now;
                s_home_phase_timeout_ms =
                    App_MoveTimeoutMs(top_distance, s_home_speed_pps);
            }
            else if (AppMotion_GetPulseCount(APP_AXIS_TRANSLATION) >= s_home_search_max_p ||
                     (uint32_t)(now - s_home_phase_start_ms) >=
                         s_home_phase_timeout_ms ||
                     !AppMotion_IsMoving(APP_AXIS_TRANSLATION))
            {
                App_FailHoming();
            }
            break;

        case APP_HOME_MOVE_TO_TOP:
            if (AppMotion_IsMoving(APP_AXIS_TRANSLATION))
            {
                if ((uint32_t)(now - s_home_phase_start_ms) >=
                    s_home_phase_timeout_ms)
                {
                    App_FailHoming();
                }
                break;
            }
            if (AppMotion_TakeDone(APP_AXIS_TRANSLATION))
            {
                s_homed[APP_AXIS_TRANSLATION] = true;
#if APP_AXIS_COUNT > 1U
                App_StartRotationHoming(now);
#else
                App_EnterReady();
#endif
            }
            else
            {
                App_FailHoming();
            }
            break;

        default:
            App_FailHoming();
            break;
    }
}

static bool App_WeldCooldownElapsed(uint32_t now)
{
    return (uint32_t)(now - s_last_weld_trigger_ms) >=
           APP_WELDER_TRIGGER_COOLDOWN_MS;
}

static void App_RecordWeldTrigger(uint32_t now)
{
    s_last_weld_trigger_ms = now;
}

static void App_StartReturnTop(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    int32_t top_p = App_PositionPulses(params, params->top_pos_mm_x10);
    uint16_t start_pps = AppParams_GetMotionStartPps(params);
    uint16_t up_pps = App_SpeedPps(params, params->up_speed_mm_s);

    PlatformOc_Set(false);
    if (App_VoltageAlarmActive())
    {
        s_alarm_action = APP_ALARM_ACTION_RETURN_TOP;
    }
    s_move_timeout_ms =
        App_MoveTimeoutMs(App_DistancePulses(top_p), up_pps);
    if (!AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, top_p,
                               up_pps, start_pps))
    {
        App_FailHoming();
        return;
    }
    s_weld_phase = APP_WELD_RETURN_TOP;
    s_weld_phase_start_ms = now;
}

#if APP_AXIS_COUNT > 1U
static int32_t App_WeldThetaPulses(const app_params_t *params)
{
    return AppUnits_DegToPulses(&params->hardware.motor_2,
                                params->rot_angle_deg);
}

static bool App_StartBottom(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    int32_t top_p = App_PositionPulses(params, params->top_pos_mm_x10);
    int32_t bottom_p =
        App_PositionPulses(params, params->bottom_pos_mm_x10);
    uint16_t start_pps = AppParams_GetMotionStartPps(params);
    uint16_t down_pps = App_SpeedPps(params, params->down_speed_mm_s);

    s_weld_committed = false;
    s_move_timeout_ms = App_MoveTimeoutMs(
        (uint32_t)((int64_t)top_p - bottom_p), down_pps);
    if (!AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, bottom_p,
                               down_pps, start_pps))
    {
        return false;
    }
    s_weld_phase = APP_WELD_TO_BOTTOM;
    s_weld_phase_start_ms = now;
    if (params->trigger_mode == APP_TRIGGER_MODE_PRESSURE)
    {
        s_weld_committed = true;
    }
    return true;
}

static bool App_StartRotationRelative(uint32_t now, int32_t delta_pulses,
                                      bool for_next_weld)
{
    const app_params_t *params = AppParams_Get();
    const app_motor_config_t *motor = &params->hardware.motor_2;
    uint32_t steps;
    uint32_t speed_raw;
    uint32_t ramp_start_raw;

    if (delta_pulses == 0)
    {
        return false;
    }
    steps = (delta_pulses < 0) ? (uint32_t)(-delta_pulses)
                               : (uint32_t)delta_pulses;
    speed_raw = AppUnits_DegPerSecToPps(motor, APP_ROT_SPEED_DEGPS);
    ramp_start_raw =
        AppUnits_DegPerSecToPps(motor, APP_ROT_SAFE_SPEED_DEGPS);
    if (speed_raw == 0U || speed_raw > APP_MOTION_MAX_SPEED_PPS ||
        ramp_start_raw == 0U ||
        ramp_start_raw > APP_MOTION_MAX_SPEED_PPS)
    {
        return false;
    }

    s_move_timeout_ms =
        App_MoveTimeoutMs(steps, (uint16_t)speed_raw);
    s_weld_phase = APP_WELD_ROTATE;
    s_weld_phase_start_ms = now;
    s_weld_committed = false;
    s_welds_rotation_for_next = for_next_weld;
    return AppMotion_StartRelative(
        APP_AXIS_ROTATION,
        (delta_pulses < 0) ? APP_MOTION_DIR_NEGATIVE
                           : APP_MOTION_DIR_POSITIVE,
        steps, (uint16_t)speed_raw, (uint16_t)ramp_start_raw);
}

static bool App_StartRotationReturnZero(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    const app_motor_config_t *motor = &params->hardware.motor_2;
    int32_t position = AppMotion_GetPosition(APP_AXIS_ROTATION);
    uint32_t speed_raw;
    uint32_t distance;

    AppMotion_Stop(APP_AXIS_ROTATION);
    if (position == 0)
    {
        App_EnterReady();
        return true;
    }
    speed_raw = AppUnits_DegPerSecToPps(motor, APP_ROT_SAFE_SPEED_DEGPS);
    if (speed_raw == 0U || speed_raw > APP_MOTION_MAX_SPEED_PPS)
    {
        return false;
    }
    distance = (position < 0) ? (uint32_t)(-position)
                              : (uint32_t)position;
    s_move_timeout_ms =
        App_MoveTimeoutMs(distance, (uint16_t)speed_raw);
    s_weld_phase = APP_WELD_ROTATE_ZERO;
    s_weld_phase_start_ms = now;
    s_weld_committed = false;
    s_welds_rotation_for_next = false;
    if (App_VoltageAlarmActive())
    {
        s_alarm_action = APP_ALARM_ACTION_RETURN_TOP;
    }
    return AppMotion_StartMoveTo(APP_AXIS_ROTATION, 0,
                                 (uint16_t)speed_raw,
                                 (uint16_t)speed_raw);
}

static void App_DualAfterTop(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    uint8_t weld_count = params->weld_count;
    int32_t theta_p;
    int32_t rotation_delta = 0;

    if (s_weld_job_aborting)
    {
        if (!App_StartRotationReturnZero(now))
        {
            App_FailHoming();
        }
        return;
    }

    theta_p = App_WeldThetaPulses(params);
    if (theta_p <= 0)
    {
        App_FailHoming();
        return;
    }

    if (s_welds_done >= weld_count)
    {
        if (weld_count >= 2U)
        {
            if (!App_StartRotationRelative(now, -theta_p, false))
            {
                App_FailHoming();
            }
        }
        else
        {
            App_EnterReady();
        }
        return;
    }

    if (weld_count == 2U)
    {
        rotation_delta = (s_welds_done == 0U) ? -theta_p : (2 * theta_p);
    }
    else if (weld_count == 3U)
    {
        if (s_welds_done == 1U)
        {
            rotation_delta = -theta_p;
        }
        else if (s_welds_done == 2U)
        {
            rotation_delta = 2 * theta_p;
        }
    }

    if (rotation_delta == 0)
    {
        if (!App_StartBottom(now))
        {
            App_FailHoming();
        }
    }
    else if (!App_StartRotationRelative(now, rotation_delta, true))
    {
        App_FailHoming();
    }
}
#endif

static void App_StartWeld(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    int32_t top_p = App_PositionPulses(params, params->top_pos_mm_x10);
    uint16_t start_pps = AppParams_GetMotionStartPps(params);
    uint16_t speed_pps;

    if (!App_WeldCooldownElapsed(now))
    {
        return;
    }

    AppMotion_StopAll();
    PlatformOc_Set(false);
    s_state = APP_STATE_WELDING;
    s_weld_phase = APP_WELD_TO_TOP;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
#if APP_AXIS_COUNT > 1U
    s_welds_done = 0U;
    s_welds_rotation_for_next = false;
    s_weld_job_aborting = false;
#endif
    s_weld_phase_start_ms = now;
    speed_pps = (top_p > AppMotion_GetPosition(APP_AXIS_TRANSLATION))
                    ? App_SpeedPps(params, params->up_speed_mm_s)
                    : App_SpeedPps(params, params->down_speed_mm_s);
    s_move_timeout_ms =
        App_MoveTimeoutMs(App_DistancePulses(top_p), speed_pps);

    if (!AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, top_p,
                               speed_pps, start_pps))
    {
        App_FailHoming();
    }
}

static void App_ProcessWeld(uint32_t now)
{
    const app_params_t *params = AppParams_Get();

#if APP_AXIS_COUNT > 1U
    if (s_weld_phase == APP_WELD_ROTATE ||
        s_weld_phase == APP_WELD_ROTATE_ZERO)
    {
        if (AppMotion_IsMoving(APP_AXIS_ROTATION))
        {
            if ((uint32_t)(now - s_weld_phase_start_ms) >=
                s_move_timeout_ms)
            {
                App_FailHoming();
            }
            return;
        }
        if (!AppMotion_TakeDone(APP_AXIS_ROTATION))
        {
            App_FailHoming();
            return;
        }
        if (s_weld_phase == APP_WELD_ROTATE &&
            s_welds_rotation_for_next)
        {
            if (!App_StartBottom(now))
            {
                App_FailHoming();
            }
        }
        else
        {
            App_EnterReady();
        }
        return;
    }
#endif

    if (s_weld_phase == APP_WELD_PRE_DELAY)
    {
        if ((int32_t)(now - s_weld_wait_until_ms) >= 0)
        {
            s_weld_committed = true;
            PlatformOc_Set(true);
            s_weld_wait_until_ms = now + params->trig_ms;
            s_weld_phase = APP_WELD_OC;
        }
        return;
    }

    if (s_weld_phase == APP_WELD_OC)
    {
        if ((int32_t)(now - s_weld_wait_until_ms) >= 0)
        {
            PlatformOc_Set(false);
            App_RecordWeldTrigger(now);
            s_weld_wait_until_ms = now + params->post_trig_ms;
            s_weld_phase = APP_WELD_POST_DELAY;
        }
        return;
    }

    if (s_weld_phase == APP_WELD_POST_DELAY ||
        s_weld_phase == APP_WELD_PRESSURE_DELAY)
    {
        if ((int32_t)(now - s_weld_wait_until_ms) >= 0)
        {
            if (s_weld_phase == APP_WELD_PRESSURE_DELAY)
            {
                App_RecordWeldTrigger(now);
            }
            App_StartReturnTop(now);
        }
        return;
    }

    if (AppMotion_IsMoving(APP_AXIS_TRANSLATION))
    {
        if ((uint32_t)(now - s_weld_phase_start_ms) >= s_move_timeout_ms)
        {
            App_FailHoming();
        }
        return;
    }

    if (!AppMotion_TakeDone(APP_AXIS_TRANSLATION))
    {
        App_FailHoming();
        return;
    }

    switch (s_weld_phase)
    {
        case APP_WELD_TO_TOP:
#if APP_AXIS_COUNT > 1U
            App_DualAfterTop(now);
#else
        {
            int32_t top_p = App_PositionPulses(params, params->top_pos_mm_x10);
            int32_t bottom_p =
                App_PositionPulses(params, params->bottom_pos_mm_x10);
            uint16_t start_pps = AppParams_GetMotionStartPps(params);
            uint16_t down_pps =
                App_SpeedPps(params, params->down_speed_mm_s);

            s_move_timeout_ms = App_MoveTimeoutMs(
                (uint32_t)((int64_t)top_p - bottom_p), down_pps);
            if (!AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, bottom_p,
                                       down_pps, start_pps))
            {
                App_FailHoming();
                return;
            }
            s_weld_phase = APP_WELD_TO_BOTTOM;
            s_weld_phase_start_ms = now;
            if (params->trigger_mode == APP_TRIGGER_MODE_PRESSURE)
            {
                s_weld_committed = true;
            }
            break;
        }
#endif
            break;

        case APP_WELD_TO_BOTTOM:
            if (params->trigger_mode == APP_TRIGGER_MODE_PRESSURE)
            {
                s_weld_wait_until_ms = now + params->delay_ms;
                s_weld_phase = APP_WELD_PRESSURE_DELAY;
            }
            else
            {
                s_weld_wait_until_ms = now + params->pre_trig_ms;
                s_weld_phase = APP_WELD_PRE_DELAY;
            }
            break;

        case APP_WELD_RETURN_TOP:
#if APP_AXIS_COUNT > 1U
            if (!s_weld_job_aborting &&
                s_welds_done < params->weld_count)
            {
                s_welds_done++;
            }
            App_DualAfterTop(now);
#else
            App_EnterReady();
#endif
            break;

        default:
            App_FailHoming();
            break;
    }
}

static void App_AbortWeldForVoltage(uint32_t now)
{
    const app_params_t *params = AppParams_Get();

    if (s_state != APP_STATE_WELDING)
    {
        return;
    }
#if APP_AXIS_COUNT > 1U
    s_weld_job_aborting = true;
#endif

    switch (s_weld_phase)
    {
        case APP_WELD_TO_TOP:
            App_StartReturnTop(now);
            break;

        case APP_WELD_TO_BOTTOM:
            if (params->trigger_mode == APP_TRIGGER_MODE_TIMED)
            {
                App_StartReturnTop(now);
            }
            else
            {
                s_alarm_action = APP_ALARM_ACTION_COMPLETE_WELD;
            }
            break;

        case APP_WELD_PRE_DELAY:
            App_StartReturnTop(now);
            break;

        case APP_WELD_OC:
        case APP_WELD_POST_DELAY:
        case APP_WELD_PRESSURE_DELAY:
            s_alarm_action = APP_ALARM_ACTION_COMPLETE_WELD;
            break;

        case APP_WELD_RETURN_TOP:
            s_alarm_action = APP_ALARM_ACTION_RETURN_TOP;
            break;

#if APP_AXIS_COUNT > 1U
        case APP_WELD_ROTATE:
            AppMotion_Stop(APP_AXIS_ROTATION);
            if (!App_StartRotationReturnZero(now))
            {
                App_FailHoming();
            }
            break;

        case APP_WELD_ROTATE_ZERO:
            break;
#endif

        default:
            App_StartReturnTop(now);
            break;
    }
}

static void App_HandleVoltageAlarm(uint32_t now)
{
    if (s_state == APP_STATE_HOMING)
    {
        s_alarm_action = APP_ALARM_ACTION_HOMING;
        return;
    }
    if (s_state == APP_STATE_WELDING)
    {
        App_AbortWeldForVoltage(now);
        return;
    }
    App_EnterVoltageFaultHold();
}

static void App_ClearVoltageAlarm(void)
{
    s_voltage_condition = APP_VOLTAGE_NONE;
    s_vbus_abnormal_samples = 0U;
    s_vbus_normal_samples = 0U;
    s_alarm_action = APP_ALARM_ACTION_NONE;

    if (s_state == APP_STATE_VOLTAGE_FAULT)
    {
        App_EnterReady();
    }
}

static app_voltage_condition_t App_ClassifyVbus(uint16_t vbus_mv)
{
    if (vbus_mv < APP_VBUS_UV_MV)
    {
        return APP_VOLTAGE_UNDER;
    }
    if (vbus_mv > APP_VBUS_OV_MV)
    {
        return APP_VOLTAGE_OVER;
    }
    return APP_VOLTAGE_NONE;
}

static void App_UpdateVoltage(uint32_t now, uint16_t vbus_mv)
{
    app_voltage_condition_t condition;

    if ((uint32_t)(now - s_vbus_sample_ms) < APP_VBUS_SAMPLE_PERIOD_MS)
    {
        return;
    }
    s_vbus_sample_ms = now;

    if (App_VoltageAlarmActive())
    {
        if (vbus_mv >= APP_VBUS_UV_RECOVERY_MV &&
            vbus_mv <= APP_VBUS_OV_RECOVERY_MV)
        {
            if (s_vbus_normal_samples < APP_VBUS_RECOVERY_SAMPLES)
            {
                s_vbus_normal_samples++;
            }
            if (s_vbus_normal_samples >= APP_VBUS_RECOVERY_SAMPLES)
            {
                App_ClearVoltageAlarm();
            }
        }
        else
        {
            s_vbus_normal_samples = 0U;
        }
        return;
    }

    if (s_state == APP_STATE_MANUAL ||
        s_state == APP_STATE_HOMING_FAULT)
    {
        s_vbus_abnormal_samples = 0U;
        s_vbus_normal_samples = 0U;
        return;
    }

    condition = App_ClassifyVbus(vbus_mv);
    if (condition == APP_VOLTAGE_NONE)
    {
        s_vbus_abnormal_samples = 0U;
        return;
    }

    if (s_vbus_abnormal_samples < APP_VBUS_ALARM_SAMPLES)
    {
        s_vbus_abnormal_samples++;
    }
    if (s_vbus_abnormal_samples >= APP_VBUS_ALARM_SAMPLES)
    {
        s_voltage_condition = condition;
        s_vbus_normal_samples = 0U;
        App_HandleVoltageAlarm(now);
    }
}

static void App_ProcessManualControls(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    uint16_t safe_pps = AppParams_GetSafePps(params);
    uint32_t step_pulses = AppParams_GetManualStepPulses(params);

    if (s_up.stable && s_down.stable)
    {
        AppMotion_StopAll();
        s_up.long_fired = true;
        s_down.long_fired = true;
        return;
    }

    if (App_ButtonPressed(&s_up) &&
        !AppMotion_StartRelative(APP_AXIS_TRANSLATION,
                                 APP_MOTION_DIR_POSITIVE, step_pulses,
                                 safe_pps, safe_pps))
    {
        App_FailHoming();
        return;
    }
    if (App_ButtonPressed(&s_down) &&
        !AppMotion_StartRelative(APP_AXIS_TRANSLATION,
                                 APP_MOTION_DIR_NEGATIVE, step_pulses,
                                 safe_pps, safe_pps))
    {
        App_FailHoming();
        return;
    }

    if (s_up.stable && !s_up.long_fired && !s_down.stable &&
        App_ButtonHeldMs(&s_up, now) >= APP_UP_DOWN_LONG_PRESS_MS)
    {
        s_up.long_fired = true;
        if (!AppMotion_StartJog(APP_AXIS_TRANSLATION,
                                APP_MOTION_DIR_POSITIVE, safe_pps))
        {
            App_FailHoming();
            return;
        }
    }
    if (s_down.stable && !s_down.long_fired && !s_up.stable &&
        App_ButtonHeldMs(&s_down, now) >= APP_UP_DOWN_LONG_PRESS_MS)
    {
        s_down.long_fired = true;
        if (!AppMotion_StartJog(APP_AXIS_TRANSLATION,
                                APP_MOTION_DIR_NEGATIVE, safe_pps))
        {
            App_FailHoming();
            return;
        }
    }

    if (App_ButtonReleased(&s_up))
    {
        if (s_up.long_fired)
        {
            AppMotion_StopAll();
        }
        s_up.long_fired = false;
    }
    if (App_ButtonReleased(&s_down))
    {
        if (s_down.long_fired)
        {
            AppMotion_StopAll();
        }
        s_down.long_fired = false;
    }
}

static void App_ProcessTrigger(uint32_t now, bool trigger_allowed)
{
    if (!trigger_allowed || !App_ButtonPressed(&s_trigger) ||
        !App_AllHomed())
    {
        return;
    }

    App_StartWeld(now);
}

void AppCore_Init(uint32_t now, const app_input_t *input)
{
    AppParams_Init();
    AppMotion_Init();

    App_ButtonInit(&s_up, input->up_pressed, now);
    App_ButtonInit(&s_down, input->down_pressed, now);
    App_ButtonInit(&s_ok, input->ok_pressed, now);
    App_ButtonInit(&s_limit, input->limit_active, now);
#if APP_AXIS_COUNT > 1U
    App_ButtonInit(&s_rotation_limit, input->rotation_limit_active, now);
#endif
    App_ButtonInit(&s_trigger, input->trigger_pressed, now);

    s_state = APP_STATE_MANUAL;
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        s_homed[i] = false;
    }
#if APP_AXIS_COUNT > 1U
    s_homing_rotation = false;
#endif
    s_vbus_mv = input->vbus_mv;
    s_home_phase = APP_HOME_SEARCH;
    s_home_phase_start_ms = now;
    s_home_phase_timeout_ms = 0U;
    s_home_speed_pps = 0U;
    s_home_release_max_p = 0U;
    s_home_release_extra_p = 0U;
    s_home_search_max_p = 0U;
    s_weld_phase = APP_WELD_NONE;
    s_weld_phase_start_ms = now;
    s_move_timeout_ms = 0U;
    s_weld_wait_until_ms = now;
    s_last_weld_trigger_ms = now - APP_WELDER_TRIGGER_COOLDOWN_MS;
    s_vbus_sample_ms = now;
    s_vbus_abnormal_samples = 0U;
    s_vbus_normal_samples = 0U;
    s_voltage_condition = APP_VOLTAGE_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
#if APP_AXIS_COUNT > 1U
    s_welds_done = 0U;
    s_welds_rotation_for_next = false;
    s_weld_job_aborting = false;
#endif
    PlatformOc_Set(false);
}

void AppCore_Process(uint32_t now, const app_input_t *input)
{
    app_state_t state_before;

    s_vbus_mv = input->vbus_mv;
    App_UpdateInputs(now, input);
    state_before = s_state;
    App_UpdateVoltage(now, input->vbus_mv);
    if (s_state != state_before)
    {
        App_UpdateHistory();
        return;
    }
    if (s_state == APP_STATE_HOMING)
    {
        App_ProcessHoming(now);
    }
    else if (s_state == APP_STATE_WELDING)
    {
        App_ProcessWeld(now);
    }

    if (s_state != state_before)
    {
        App_UpdateHistory();
        return;
    }

    switch (s_state)
    {
        case APP_STATE_MANUAL:
            App_ProcessManualControls(now);
            if (s_state == APP_STATE_MANUAL && App_ButtonPressed(&s_ok))
            {
                App_StartHoming(now);
            }
            break;

        case APP_STATE_READY:
            App_ProcessTrigger(now, input->trigger_allowed);
            break;

        case APP_STATE_HOMING_FAULT:
            if (App_AnyButtonPressed())
            {
                App_ExitHomingFault();
            }
            break;

        case APP_STATE_VOLTAGE_FAULT:
            break;

        default:
            break;
    }

    App_UpdateHistory();
}

void AppCore_EnterManual(void)
{
    AppMotion_StopAll();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        s_homed[i] = false;
    }
#if APP_AXIS_COUNT > 1U
    s_homing_rotation = false;
#endif
    s_state = APP_STATE_MANUAL;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
#if APP_AXIS_COUNT > 1U
    s_welds_done = 0U;
    s_welds_rotation_for_next = false;
    s_weld_job_aborting = false;
#endif
}

bool AppCore_PreviewPosition(int32_t target_pos)
{
    uint16_t speed_pps;

    if (s_state != APP_STATE_READY || !App_AllHomed() ||
        App_VoltageAlarmActive())
    {
        return false;
    }
    speed_pps = AppParams_GetSafePps(AppParams_Get());

    if (!AppMotion_StartMoveTo(APP_AXIS_TRANSLATION, target_pos,
                               speed_pps, speed_pps))
    {
        App_FailHoming();
        return false;
    }
    return true;
}

void AppCore_GetStatus(app_core_status_t *status)
{
    memset(status, 0, sizeof(*status));
    status->state = s_state;
    status->homed = App_AllHomed();
    status->position = AppMotion_GetPosition(APP_AXIS_TRANSLATION);
    status->moving = AppMotion_IsMoving(APP_AXIS_TRANSLATION);
    status->jogging = AppMotion_IsJogging(APP_AXIS_TRANSLATION);
    status->motor_enabled = PlatformMotor_IsEnabled();
    status->step_low = PlatformMotion_StepIsLow(APP_AXIS_TRANSLATION);
    status->vbus_mv = s_vbus_mv;
    status->voltage_condition = s_voltage_condition;
    status->weld_committed = s_weld_committed;
    status->alarm_action = s_alarm_action;
    status->weld_phase = s_weld_phase;
#if APP_AXIS_COUNT > 1U
    status->translation_homed = s_homed[APP_AXIS_TRANSLATION];
    status->rotation_homed = s_homed[APP_AXIS_ROTATION];
    status->rotation_position = AppMotion_GetPosition(APP_AXIS_ROTATION);
    status->rotation_moving = AppMotion_IsMoving(APP_AXIS_ROTATION);
    status->rotation_jogging = AppMotion_IsJogging(APP_AXIS_ROTATION);
    status->rotation_step_low = PlatformMotion_StepIsLow(APP_AXIS_ROTATION);
#endif
}
