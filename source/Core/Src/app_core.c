#include "app_core.h"
#include "app_motion.h"
#include "app_params.h"
#include "app_platform.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define APP_BUTTON_DEBOUNCE_MS            20U
#define APP_MANUAL_STEP_PULSES            16U
#define APP_MANUAL_SPEED_PPS              405U
#define APP_UP_DOWN_LONG_PRESS_MS         300U
#define APP_HOME_SPEED_PPS                320U
#define APP_HOME_RELEASE_EXTRA_PULSES     100U
#define APP_HOME_RELEASE_MAX_PULSES       500U
#define APP_HOME_SEARCH_MAX_PULSES        3720U
#define APP_HOME_RELEASE_TIMEOUT_MS       3000U
#define APP_HOME_SEARCH_TIMEOUT_MS        12000U
#define APP_HOME_TOP_TIMEOUT_MS           10000U
#define APP_WELD_MOVE_TIMEOUT_MS          30000U
#define APP_WELDER_TRIGGER_COOLDOWN_MS    500U

typedef enum
{
    APP_HOME_RELEASE = 0,
    APP_HOME_RELEASE_EXTRA,
    APP_HOME_SEARCH,
    APP_HOME_MOVE_TO_TOP
} app_home_phase_t;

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
static bool s_homed;
static uint16_t s_vbus_mv;

static app_button_t s_up;
static app_button_t s_down;
static app_button_t s_ok;
static app_button_t s_limit;
static app_button_t s_trigger;

static app_home_phase_t s_home_phase;
static uint32_t s_home_phase_start_ms;

static app_weld_phase_t s_weld_phase;
static uint32_t s_weld_phase_start_ms;
static uint32_t s_weld_wait_until_ms;
static uint32_t s_last_weld_trigger_ms;
static bool s_weld_trigger_recorded;
static uint32_t s_vbus_sample_ms;
static uint8_t s_vbus_abnormal_samples;
static uint8_t s_vbus_normal_samples;
static app_voltage_condition_t s_voltage_condition;
static bool s_weld_committed;
static app_alarm_action_t s_alarm_action;

static bool App_VoltageAlarmActive(void)
{
    return s_voltage_condition != APP_VOLTAGE_NONE;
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
    App_ButtonUpdate(&s_trigger, input->trigger_pressed, now);
}

static void App_UpdateHistory(void)
{
    s_up.was_stable = s_up.stable;
    s_down.was_stable = s_down.stable;
    s_ok.was_stable = s_ok.stable;
    s_limit.was_stable = s_limit.stable;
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

static void App_DisableMotionBounds(void)
{
    (void)AppMotion_SetBounds(false, 0, 0);
}

static bool App_EnableMotionBounds(void)
{
    const app_params_t *params = AppParams_Get();
    uint32_t pulses_per_mm = AppParams_GetPulsesPerMm(params);

    if (!AppParams_IsUsable() || pulses_per_mm == 0U)
    {
        return false;
    }

    return AppMotion_SetBounds(true,
                               AppParams_GetBottomLimit(params),
                               AppParams_GetTopLimit(params));
}

static void App_EnterFault(app_state_t fault_state)
{
    AppMotion_Stop();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    s_state = fault_state;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
}

static void App_FailMotion(void)
{
    s_homed = false;
    App_EnterFault(APP_STATE_FAULT);
}

static void App_FailHoming(void)
{
    s_homed = false;
    App_EnterFault(APP_STATE_HOMING_FAULT);
}

static void App_EnterVoltageFaultHold(void)
{
    AppMotion_Stop();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    s_state = APP_STATE_VOLTAGE_FAULT;
    s_weld_phase = APP_WELD_NONE;
    s_alarm_action = APP_ALARM_ACTION_HOLD;
}

static void App_EnterReady(void)
{
    if (App_VoltageAlarmActive())
    {
        App_EnterVoltageFaultHold();
        return;
    }
    AppMotion_Stop();
    PlatformOc_Set(false);
    if (!App_EnableMotionBounds())
    {
        s_homed = false;
        App_EnterFault(APP_STATE_FAULT);
        return;
    }
    s_state = APP_STATE_READY;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
}

static void App_ExitFault(void)
{
    if (App_VoltageAlarmActive())
    {
        return;
    }
    AppMotion_Stop();
    PlatformOc_Set(false);
    s_weld_phase = APP_WELD_NONE;
    if (s_homed)
    {
        App_EnterReady();
    }
    else
    {
        App_DisableMotionBounds();
        s_state = APP_STATE_MANUAL;
    }
}

static void App_StartHoming(uint32_t now)
{
    AppMotion_Stop();
    App_DisableMotionBounds();
    PlatformOc_Set(false);
    s_homed = false;
    s_state = APP_STATE_HOMING;
    s_weld_phase = APP_WELD_NONE;
    s_weld_committed = false;
    s_alarm_action = App_VoltageAlarmActive()
                           ? APP_ALARM_ACTION_HOMING
                           : APP_ALARM_ACTION_NONE;
    s_home_phase_start_ms = now;

    if (App_LimitActive())
    {
        s_home_phase = APP_HOME_RELEASE;
        if (!AppMotion_StartJog(APP_MOTION_DIR_DOWN, APP_HOME_SPEED_PPS))
        {
            App_FailHoming();
        }
    }
    else
    {
        s_home_phase = APP_HOME_SEARCH;
        if (!AppMotion_StartJog(APP_MOTION_DIR_UP, APP_HOME_SPEED_PPS))
        {
            App_FailHoming();
        }
    }
}

static void App_ProcessHoming(uint32_t now)
{
    switch (s_home_phase)
    {
        case APP_HOME_RELEASE:
            if (App_LimitActive())
            {
                if (AppMotion_GetPulseCount() >= APP_HOME_RELEASE_MAX_PULSES ||
                    (uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_RELEASE_TIMEOUT_MS ||
                    !AppMotion_IsMoving())
                {
                    App_FailHoming();
                }
            }
            else
            {
                AppMotion_Stop();
                if (!AppMotion_StartRelative(APP_MOTION_DIR_DOWN,
                                             APP_HOME_RELEASE_EXTRA_PULSES,
                                             APP_HOME_SPEED_PPS))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_RELEASE_EXTRA;
                s_home_phase_start_ms = now;
            }
            break;

        case APP_HOME_RELEASE_EXTRA:
            if (AppMotion_IsMoving())
            {
                if ((uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_RELEASE_TIMEOUT_MS)
                {
                    App_FailHoming();
                }
                break;
            }
            if (AppMotion_TakeDone())
            {
                if (!AppMotion_StartJog(APP_MOTION_DIR_UP, APP_HOME_SPEED_PPS))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_SEARCH;
                s_home_phase_start_ms = now;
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

                AppMotion_Stop();
                AppMotion_SetPosition(0);
                if (!AppParams_IsUsable() ||
                    !AppMotion_StartMoveTo(params->top_pos, APP_HOME_SPEED_PPS))
                {
                    App_FailHoming();
                    return;
                }
                s_home_phase = APP_HOME_MOVE_TO_TOP;
                s_home_phase_start_ms = now;
            }
            else if (AppMotion_GetPulseCount() >= APP_HOME_SEARCH_MAX_PULSES ||
                     (uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_SEARCH_TIMEOUT_MS ||
                     !AppMotion_IsMoving())
            {
                App_FailHoming();
            }
            break;

        case APP_HOME_MOVE_TO_TOP:
            if (AppMotion_IsMoving())
            {
                if ((uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_TOP_TIMEOUT_MS)
                {
                    App_FailHoming();
                }
                break;
            }
            if (AppMotion_TakeDone())
            {
                s_homed = true;
                App_EnterReady();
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
    return !s_weld_trigger_recorded ||
           ((uint32_t)(now - s_last_weld_trigger_ms) >= APP_WELDER_TRIGGER_COOLDOWN_MS);
}

static void App_RecordWeldTrigger(uint32_t now)
{
    s_last_weld_trigger_ms = now;
    s_weld_trigger_recorded = true;
}

static void App_StartReturnTop(uint32_t now)
{
    const app_params_t *params = AppParams_Get();

    PlatformOc_Set(false);
    if (App_VoltageAlarmActive())
    {
        s_alarm_action = APP_ALARM_ACTION_RETURN_TOP;
    }
    if (!AppMotion_StartMoveTo(params->top_pos, params->up_speed_pps))
    {
        App_FailMotion();
        return;
    }
    s_weld_phase = APP_WELD_RETURN_TOP;
    s_weld_phase_start_ms = now;
}

static void App_StartWeld(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    uint16_t speed_pps;

    if (!s_homed || !AppParams_IsUsable())
    {
        App_FailMotion();
        return;
    }
    if (App_VoltageAlarmActive())
    {
        return;
    }
    if (!App_WeldCooldownElapsed(now) || !App_EnableMotionBounds())
    {
        return;
    }

    AppMotion_Stop();
    PlatformOc_Set(false);
    s_state = APP_STATE_WELDING;
    s_weld_phase = APP_WELD_TO_TOP;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
    s_weld_phase_start_ms = now;
    speed_pps = (params->top_pos > AppMotion_GetPosition())
                    ? params->up_speed_pps
                    : params->down_speed_pps;

    if (!AppMotion_StartMoveTo(params->top_pos, speed_pps))
    {
        App_FailMotion();
    }
}

static void App_ProcessWeld(uint32_t now)
{
    const app_params_t *params = AppParams_Get();

    if (s_weld_phase == APP_WELD_PRE_DELAY)
    {
        if ((int32_t)(now - s_weld_wait_until_ms) >= 0)
        {
            App_RecordWeldTrigger(now);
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
            App_StartReturnTop(now);
        }
        return;
    }

    if (AppMotion_IsMoving())
    {
        if ((uint32_t)(now - s_weld_phase_start_ms) >= APP_WELD_MOVE_TIMEOUT_MS)
        {
            App_FailMotion();
        }
        return;
    }

    if (!AppMotion_TakeDone())
    {
        App_FailMotion();
        return;
    }

    switch (s_weld_phase)
    {
        case APP_WELD_TO_TOP:
            if (!AppMotion_StartMoveTo(params->bottom_pos, params->down_speed_pps))
            {
                App_FailMotion();
                return;
            }
            s_weld_phase = APP_WELD_TO_BOTTOM;
            s_weld_phase_start_ms = now;
            if (params->trigger_mode == APP_TRIGGER_MODE_PRESSURE)
            {
                s_weld_committed = true;
            }
            break;

        case APP_WELD_TO_BOTTOM:
            if (params->trigger_mode == APP_TRIGGER_MODE_PRESSURE)
            {
                App_RecordWeldTrigger(now);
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
            App_EnterReady();
            break;

        default:
            App_FailMotion();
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
    if (!s_homed && s_state != APP_STATE_MANUAL)
    {
        App_StartHoming(now);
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
        if (s_homed)
        {
            App_EnterReady();
        }
        else
        {
            AppMotion_Stop();
            App_DisableMotionBounds();
            PlatformOc_Set(false);
            s_weld_phase = APP_WELD_NONE;
            s_weld_committed = false;
            s_state = APP_STATE_MANUAL;
        }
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
        s_state == APP_STATE_HOMING_FAULT ||
        s_state == APP_STATE_FAULT)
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
    if (!s_homed && AppMotion_IsMoving() &&
        AppMotion_GetDirection() == APP_MOTION_DIR_UP && App_LimitActive())
    {
        AppMotion_Stop();
        s_up.long_fired = true;
    }

    if (s_up.stable && s_down.stable)
    {
        AppMotion_Stop();
        s_up.long_fired = true;
        s_down.long_fired = true;
        return;
    }

    if (App_ButtonPressed(&s_up) &&
        !AppMotion_StartRelative(APP_MOTION_DIR_UP, APP_MANUAL_STEP_PULSES,
                                 APP_MANUAL_SPEED_PPS))
    {
        App_FailMotion();
        return;
    }
    if (App_ButtonPressed(&s_down) &&
        !AppMotion_StartRelative(APP_MOTION_DIR_DOWN, APP_MANUAL_STEP_PULSES,
                                 APP_MANUAL_SPEED_PPS))
    {
        App_FailMotion();
        return;
    }

    if (s_up.stable && !s_up.long_fired && !s_down.stable &&
        App_ButtonHeldMs(&s_up, now) >= APP_UP_DOWN_LONG_PRESS_MS)
    {
        s_up.long_fired = true;
        if (!AppMotion_StartJog(APP_MOTION_DIR_UP, APP_MANUAL_SPEED_PPS))
        {
            App_FailMotion();
            return;
        }
    }
    if (s_down.stable && !s_down.long_fired && !s_up.stable &&
        App_ButtonHeldMs(&s_down, now) >= APP_UP_DOWN_LONG_PRESS_MS)
    {
        s_down.long_fired = true;
        if (!AppMotion_StartJog(APP_MOTION_DIR_DOWN, APP_MANUAL_SPEED_PPS))
        {
            App_FailMotion();
            return;
        }
    }

    if (App_ButtonReleased(&s_up))
    {
        if (s_up.long_fired)
        {
            AppMotion_Stop();
        }
        s_up.long_fired = false;
    }
    if (App_ButtonReleased(&s_down))
    {
        if (s_down.long_fired)
        {
            AppMotion_Stop();
        }
        s_down.long_fired = false;
    }
}

static void App_ProcessTrigger(uint32_t now)
{
    if (!App_ButtonPressed(&s_trigger) || !s_homed)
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
    App_ButtonInit(&s_trigger, input->trigger_pressed, now);

    s_state = APP_STATE_MANUAL;
    s_homed = false;
    s_vbus_mv = input->vbus_mv;
    s_home_phase = APP_HOME_SEARCH;
    s_home_phase_start_ms = now;
    s_weld_phase = APP_WELD_NONE;
    s_weld_phase_start_ms = now;
    s_weld_wait_until_ms = now;
    s_last_weld_trigger_ms = now;
    s_weld_trigger_recorded = false;
    s_vbus_sample_ms = now;
    s_vbus_abnormal_samples = 0U;
    s_vbus_normal_samples = 0U;
    s_voltage_condition = APP_VOLTAGE_NONE;
    s_weld_committed = false;
    s_alarm_action = APP_ALARM_ACTION_NONE;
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
            App_ProcessTrigger(now);
            break;

        case APP_STATE_HOMING_FAULT:
        case APP_STATE_FAULT:
            if (App_AnyButtonPressed())
            {
                App_ExitFault();
            }
            break;

        case APP_STATE_VOLTAGE_FAULT:
            break;

        default:
            break;
    }

    App_UpdateHistory();
}

void AppCore_OnPulse(void)
{
    AppMotion_OnPulse();
}

void AppCore_GetStatus(app_core_status_t *status)
{
    memset(status, 0, sizeof(*status));
    status->state = s_state;
    status->homed = s_homed;
    status->position = AppMotion_GetPosition();
    status->moving = AppMotion_IsMoving();
    status->jogging = AppMotion_IsJogging();
    status->motor_enabled = PlatformMotor_IsEnabled();
    status->step_low = PlatformMotion_StepIsLow();
    status->vbus_mv = s_vbus_mv;
    status->voltage_condition = s_voltage_condition;
    status->weld_committed = s_weld_committed;
    status->alarm_action = s_alarm_action;
    status->weld_phase = s_weld_phase;
}
