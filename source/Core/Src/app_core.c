#include "app_core.h"
#include "app_motion.h"
#include "app_params.h"
#include "app_platform.h"
#include "app_view.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define APP_BUTTON_DEBOUNCE_MS            20U
#define APP_MANUAL_STEP_PULSES            16U    /* placeholder */
#define APP_MANUAL_SPEED_PPS              405U    /* placeholder */
#define APP_UP_DOWN_LONG_PRESS_MS         300U
#define APP_EDIT_REPEAT_DELAY_MS          500U
#define APP_EDIT_REPEAT_PERIOD_MS         100U
#define APP_EDIT_SPEED_PPS                405U    /* placeholder */
#define APP_EDIT_TIME_STEP_MS             10U     /* placeholder */
#define APP_EDIT_SPEED_STEP_PPS           32U     /* placeholder */
#define APP_EDIT_POS_STEP_PULSES          16      /* placeholder */
#define APP_HOME_SPEED_PPS                405U    /* placeholder */
#define APP_HOME_RELEASE_EXTRA_PULSES     100U    /* placeholder */
#define APP_HOME_RELEASE_MAX_PULSES       500U    /* placeholder */
#define APP_HOME_SEARCH_MAX_PULSES        3720U   /* placeholder */
#define APP_HOME_RELEASE_TIMEOUT_MS       3000U   /* placeholder */
#define APP_HOME_SEARCH_TIMEOUT_MS        12000U  /* placeholder */
#define APP_HOME_TOP_TIMEOUT_MS           10000U  /* placeholder */
#define APP_WELD_MOVE_TIMEOUT_MS          30000U  /* placeholder */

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
    uint32_t repeat_ms;
} app_button_t;

static app_state_t s_state;
static bool s_homed;
static uint16_t s_battery_mv;
static uint8_t s_selected_param;

static app_button_t s_up;
static app_button_t s_down;
static app_button_t s_trig;
static app_button_t s_origin;
static app_button_t s_foot;

static app_home_phase_t s_home_phase;
static uint32_t s_home_phase_start_ms;

static app_weld_phase_t s_weld_phase;
static uint32_t s_weld_phase_start_ms;
static uint32_t s_weld_wait_until_ms;

static uint8_t s_edit_index;
static app_params_t s_edit_params;
static app_params_t s_edit_original_params;
static bool s_save_pending;
static int8_t s_edit_repeat_direction;
static int32_t s_edit_move_target;
static bool s_edit_move_target_valid;

static app_view_state_t s_view;
static bool s_view_valid;

static void App_ButtonInit(app_button_t *button, bool raw, uint32_t now)
{
    button->raw = raw;
    button->stable = raw;
    button->was_stable = raw;
    button->long_fired = false;
    button->changed_ms = now;
    button->press_ms = raw ? now : 0U;
    button->repeat_ms = now;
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
            button->repeat_ms = now;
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
    App_ButtonUpdate(&s_trig, input->trig_pressed, now);
    App_ButtonUpdate(&s_origin, input->origin_active, now);
    App_ButtonUpdate(&s_foot, input->foot_pressed, now);
}

static void App_UpdateHistory(void)
{
    s_up.was_stable = s_up.stable;
    s_down.was_stable = s_down.stable;
    s_trig.was_stable = s_trig.stable;
    s_origin.was_stable = s_origin.stable;
    s_foot.was_stable = s_foot.stable;
}

static bool App_AnyButtonPressed(void)
{
    return App_ButtonPressed(&s_up) ||
           App_ButtonPressed(&s_down) ||
           App_ButtonPressed(&s_trig);
}

static bool App_OriginActive(void)
{
    return s_origin.stable;
}

static int32_t App_ClampI32(int64_t value)
{
    if (value < INT32_MIN)
    {
        return INT32_MIN;
    }
    if (value > INT32_MAX)
    {
        return INT32_MAX;
    }
    return (int32_t)value;
}

static void App_ResetEdit(void)
{
    s_save_pending = false;
    s_edit_repeat_direction = 0;
    s_edit_move_target_valid = false;
}

static void App_EnterMenu(void)
{
    AppMotion_Stop();
    PlatformOc_Set(false);
    s_state = APP_STATE_MENU;
    s_weld_phase = APP_WELD_NONE;
    App_ResetEdit();
}

static void App_EnterError(void)
{
    AppMotion_Stop();
    PlatformOc_Set(false);
    s_state = APP_STATE_ERROR;
    s_weld_phase = APP_WELD_NONE;
    App_ResetEdit();
}

static void App_FailMotion(void)
{
    s_homed = false;
    App_EnterError();
}

static void App_ExitNotice(void)
{
    AppMotion_Stop();
    PlatformOc_Set(false);
    s_weld_phase = APP_WELD_NONE;
    App_ResetEdit();
    if (s_state == APP_STATE_LOW_VOLTAGE)
    {
        s_state = APP_STATE_MENU;
    }
    else
    {
        s_state = s_homed ? APP_STATE_MENU : APP_STATE_MANUAL;
    }
}

static void App_StartHoming(uint32_t now)
{
    AppMotion_Stop();
    PlatformOc_Set(false);
    App_ResetEdit();
    s_homed = false;
    s_state = APP_STATE_HOMING;
    s_home_phase_start_ms = now;

    if (App_OriginActive())
    {
        s_home_phase = APP_HOME_RELEASE;
        if (!AppMotion_StartJog(APP_MOTION_DIR_DOWN, APP_HOME_SPEED_PPS))
        {
            App_FailMotion();
        }
    }
    else
    {
        s_home_phase = APP_HOME_SEARCH;
        if (!AppMotion_StartJog(APP_MOTION_DIR_UP, APP_HOME_SPEED_PPS))
        {
            App_FailMotion();
        }
    }
}

static void App_ProcessHoming(uint32_t now)
{
    switch (s_home_phase)
    {
        case APP_HOME_RELEASE:
            if (App_OriginActive())
            {
                if (AppMotion_GetPulseCount() >= APP_HOME_RELEASE_MAX_PULSES ||
                    (uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_RELEASE_TIMEOUT_MS ||
                    !AppMotion_IsMoving())
                {
                    App_FailMotion();
                }
            }
            else
            {
                AppMotion_Stop();
                if (!AppMotion_StartRelative(APP_MOTION_DIR_DOWN,
                                             APP_HOME_RELEASE_EXTRA_PULSES,
                                             APP_HOME_SPEED_PPS))
                {
                    App_FailMotion();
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
                    App_FailMotion();
                }
                break;
            }
            if (AppMotion_TakeDone())
            {
                if (!AppMotion_StartJog(APP_MOTION_DIR_UP, APP_HOME_SPEED_PPS))
                {
                    App_FailMotion();
                    return;
                }
                s_home_phase = APP_HOME_SEARCH;
                s_home_phase_start_ms = now;
            }
            else
            {
                App_FailMotion();
            }
            break;

        case APP_HOME_SEARCH:
            if (App_OriginActive())
            {
                const app_params_t *params = AppParams_Get();

                AppMotion_Stop();
                AppMotion_SetPosition(0);
                if (!AppParams_IsUsable() ||
                    !AppMotion_StartMoveTo(params->top_pos, APP_HOME_SPEED_PPS))
                {
                    App_FailMotion();
                    return;
                }
                s_home_phase = APP_HOME_MOVE_TO_TOP;
                s_home_phase_start_ms = now;
            }
            else if (AppMotion_GetPulseCount() >= APP_HOME_SEARCH_MAX_PULSES ||
                     (uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_SEARCH_TIMEOUT_MS ||
                     !AppMotion_IsMoving())
            {
                App_FailMotion();
            }
            break;

        case APP_HOME_MOVE_TO_TOP:
            if (AppMotion_IsMoving())
            {
                if ((uint32_t)(now - s_home_phase_start_ms) >= APP_HOME_TOP_TIMEOUT_MS)
                {
                    App_FailMotion();
                }
                break;
            }
            if (AppMotion_TakeDone())
            {
                s_homed = true;
                App_EnterMenu();
            }
            else
            {
                App_FailMotion();
            }
            break;

        default:
            App_FailMotion();
            break;
    }
}

static void App_StartWeld(uint32_t now)
{
    const app_params_t *params = AppParams_Get();
    uint16_t speed_pps;

    AppMotion_Stop();
    PlatformOc_Set(false);
    App_ResetEdit();
    s_state = APP_STATE_WELD;
    s_weld_phase = APP_WELD_TO_TOP;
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

    if (s_weld_phase == APP_WELD_POST_DELAY)
    {
        if ((int32_t)(now - s_weld_wait_until_ms) >= 0)
        {
            if (!AppMotion_StartMoveTo(params->top_pos, params->up_speed_pps))
            {
                App_FailMotion();
                return;
            }
            s_weld_phase = APP_WELD_RETURN_TOP;
            s_weld_phase_start_ms = now;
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
            break;

        case APP_WELD_TO_BOTTOM:
            s_weld_wait_until_ms = now + params->pre_trig_ms;
            s_weld_phase = APP_WELD_PRE_DELAY;
            break;

        case APP_WELD_RETURN_TOP:
            PlatformOc_Set(false);
            App_EnterMenu();
            break;

        default:
            App_FailMotion();
            break;
    }
}

static void App_StartEdit(void)
{
    if (s_state != APP_STATE_MENU || !s_homed)
    {
        return;
    }

    s_edit_params = *AppParams_Get();
    s_edit_original_params = s_edit_params;
    s_edit_index = s_selected_param;
    s_state = APP_STATE_EDIT;
    App_ResetEdit();
}

static bool App_ApplyEditTarget(void)
{
    int32_t target = (s_edit_index == APP_PARAM_BOTTOM_POS)
                         ? s_edit_params.bottom_pos
                         : s_edit_params.top_pos;

    if (!AppMotion_SetTarget(target, APP_EDIT_SPEED_PPS))
    {
        App_FailMotion();
        return false;
    }

    s_edit_move_target = target;
    s_edit_move_target_valid = true;
    return true;
}

static bool App_AdjustEdit(int8_t direction)
{
    int8_t sign = (direction > 0) ? 1 : -1;

    if (s_state != APP_STATE_EDIT || s_save_pending)
    {
        return false;
    }

    switch (s_edit_index)
    {
        case APP_PARAM_DOWN_SPEED_PPS:
        case APP_PARAM_UP_SPEED_PPS:
        {
            uint16_t *speed = (s_edit_index == APP_PARAM_DOWN_SPEED_PPS)
                                  ? &s_edit_params.down_speed_pps
                                  : &s_edit_params.up_speed_pps;
            int32_t value = (int32_t)*speed +
                            (sign * (int32_t)APP_EDIT_SPEED_STEP_PPS);

            if (value < (int32_t)APP_PARAMS_MIN_SPEED_PPS)
            {
                value = (int32_t)APP_PARAMS_MIN_SPEED_PPS;
            }
            if (value > (int32_t)APP_PARAMS_MAX_SPEED_PPS)
            {
                value = (int32_t)APP_PARAMS_MAX_SPEED_PPS;
            }
            *speed = (uint16_t)value;
            break;
        }

        case APP_PARAM_BOTTOM_POS:
        {
            int64_t value = (int64_t)s_edit_params.bottom_pos +
                            ((int64_t)sign * APP_EDIT_POS_STEP_PULSES);
            int64_t max_bottom = (int64_t)s_edit_params.top_pos - 1;

            if (value < (int64_t)APP_PARAMS_MIN_BOTTOM_POS)
            {
                value = (int64_t)APP_PARAMS_MIN_BOTTOM_POS;
            }
            if (value > max_bottom)
            {
                value = max_bottom;
            }
            s_edit_params.bottom_pos = App_ClampI32(value);
            return App_ApplyEditTarget();
        }

        case APP_PARAM_TOP_POS:
        {
            int64_t value = (int64_t)s_edit_params.top_pos +
                            ((int64_t)sign * APP_EDIT_POS_STEP_PULSES);
            int64_t min_top = (int64_t)s_edit_params.bottom_pos + 1;

            if (value < min_top)
            {
                value = min_top;
            }
            if (value > (int64_t)APP_PARAMS_MAX_TOP_POS)
            {
                value = (int64_t)APP_PARAMS_MAX_TOP_POS;
            }
            s_edit_params.top_pos = App_ClampI32(value);
            return App_ApplyEditTarget();
        }

        case APP_PARAM_TRIG_MS:
        {
            int32_t value = (int32_t)s_edit_params.trig_ms +
                            (sign * (int32_t)APP_EDIT_TIME_STEP_MS);

            if (value < (int32_t)APP_PARAMS_MIN_TIME_MS)
            {
                value = (int32_t)APP_PARAMS_MIN_TIME_MS;
            }
            if (value > (int32_t)APP_PARAMS_MAX_TIME_MS)
            {
                value = (int32_t)APP_PARAMS_MAX_TIME_MS;
            }
            s_edit_params.trig_ms = (uint16_t)value;
            break;
        }

        default:
            return false;
    }

    return true;
}

static void App_RequestSave(void)
{
    if (s_state != APP_STATE_EDIT)
    {
        return;
    }

    s_edit_repeat_direction = 0;

    if (!AppParams_IsValid(&s_edit_params))
    {
        App_EnterError();
        return;
    }

    if (s_edit_index == APP_PARAM_BOTTOM_POS || s_edit_index == APP_PARAM_TOP_POS)
    {
        if (AppMotion_IsMoving())
        {
            s_save_pending = true;
            return;
        }
        if (s_edit_move_target_valid &&
            AppMotion_GetPosition() != s_edit_move_target)
        {
            App_FailMotion();
            return;
        }
    }

    if (AppParams_Save(&s_edit_params))
    {
        App_EnterMenu();
    }
    else
    {
        App_EnterError();
    }
}

static void App_ProcessEdit(void)
{
    if (!s_save_pending)
    {
        return;
    }
    if (AppMotion_IsMoving())
    {
        return;
    }
    if (!s_edit_move_target_valid ||
        AppMotion_GetPosition() != s_edit_move_target)
    {
        App_FailMotion();
        return;
    }

    if (AppParams_Save(&s_edit_params))
    {
        App_EnterMenu();
    }
    else
    {
        App_EnterError();
    }
}

static void App_SelectParam(int8_t delta)
{
    int16_t next = (int16_t)s_selected_param + delta;

    if (next < 0)
    {
        next = APP_PARAM_COUNT - 1;
    }
    if (next >= APP_PARAM_COUNT)
    {
        next = 0;
    }
    s_selected_param = (uint8_t)next;
}

static void App_ProcessManualControls(uint32_t now)
{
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

static void App_ProcessEditControls(uint32_t now)
{
    if (s_save_pending)
    {
        return;
    }

    if (s_up.stable && s_down.stable)
    {
        s_edit_repeat_direction = 0;
        s_up.long_fired = true;
        s_down.long_fired = true;
        return;
    }

    if (App_ButtonPressed(&s_up))
    {
        if (!App_AdjustEdit(1))
        {
            return;
        }
        s_edit_repeat_direction = 1;
        s_up.long_fired = false;
        s_up.repeat_ms = now;
    }
    if (App_ButtonPressed(&s_down))
    {
        if (!App_AdjustEdit(-1))
        {
            return;
        }
        s_edit_repeat_direction = -1;
        s_down.long_fired = false;
        s_down.repeat_ms = now;
    }

    if (s_edit_repeat_direction > 0 && s_up.stable && !s_down.stable)
    {
        if (!s_up.long_fired &&
            App_ButtonHeldMs(&s_up, now) >= APP_EDIT_REPEAT_DELAY_MS)
        {
            if (!App_AdjustEdit(1))
            {
                return;
            }
            s_up.long_fired = true;
            s_up.repeat_ms = now;
        }
        else if (s_up.long_fired &&
                 (uint32_t)(now - s_up.repeat_ms) >= APP_EDIT_REPEAT_PERIOD_MS)
        {
            if (!App_AdjustEdit(1))
            {
                return;
            }
            s_up.repeat_ms = now;
        }
    }
    else if (s_edit_repeat_direction < 0 && s_down.stable && !s_up.stable)
    {
        if (!s_down.long_fired &&
            App_ButtonHeldMs(&s_down, now) >= APP_EDIT_REPEAT_DELAY_MS)
        {
            if (!App_AdjustEdit(-1))
            {
                return;
            }
            s_down.long_fired = true;
            s_down.repeat_ms = now;
        }
        else if (s_down.long_fired &&
                 (uint32_t)(now - s_down.repeat_ms) >= APP_EDIT_REPEAT_PERIOD_MS)
        {
            if (!App_AdjustEdit(-1))
            {
                return;
            }
            s_down.repeat_ms = now;
        }
    }

    if (App_ButtonReleased(&s_up))
    {
        if (s_edit_repeat_direction > 0)
        {
            s_edit_repeat_direction = 0;
        }
        s_up.long_fired = false;
    }
    if (App_ButtonReleased(&s_down))
    {
        if (s_edit_repeat_direction < 0)
        {
            s_edit_repeat_direction = 0;
        }
        s_down.long_fired = false;
    }
}

static void App_ProcessMenuControls(void)
{
    if (App_ButtonPressed(&s_up) && !s_down.stable)
    {
        App_SelectParam(-1);
    }
    else if (App_ButtonPressed(&s_down) && !s_up.stable)
    {
        App_SelectParam(1);
    }
}

static void App_ProcessTrig(uint32_t now)
{
    if (!App_ButtonPressed(&s_trig))
    {
        return;
    }

    switch (s_state)
    {
        case APP_STATE_MANUAL:
            App_StartHoming(now);
            break;
        case APP_STATE_MENU:
            App_StartEdit();
            break;
        case APP_STATE_EDIT:
            App_RequestSave();
            break;
        default:
            break;
    }
}

static void App_ProcessFoot(uint32_t now)
{
    if (s_state != APP_STATE_MENU ||
        !App_ButtonPressed(&s_foot) ||
        !s_homed)
    {
        return;
    }

    if (s_battery_mv < APP_BATTERY_LOW_MV)
    {
        AppMotion_Stop();
        PlatformOc_Set(false);
        s_state = APP_STATE_LOW_VOLTAGE;
        s_weld_phase = APP_WELD_NONE;
        App_ResetEdit();
        return;
    }

    App_StartWeld(now);
}

static app_view_screen_t App_ViewScreen(void)
{
    switch (s_state)
    {
        case APP_STATE_MANUAL:
            return APP_VIEW_SCREEN_MANUAL;
        case APP_STATE_HOMING:
            return APP_VIEW_SCREEN_HOMING;
        case APP_STATE_MENU:
            return APP_VIEW_SCREEN_MENU;
        case APP_STATE_EDIT:
            return APP_VIEW_SCREEN_EDIT;
        case APP_STATE_WELD:
            return APP_VIEW_SCREEN_WELD;
        case APP_STATE_LOW_VOLTAGE:
            return APP_VIEW_SCREEN_LOW_VOLTAGE;
        case APP_STATE_ERROR:
            return APP_VIEW_SCREEN_ERROR;
        default:
            return APP_VIEW_SCREEN_MANUAL;
    }
}

static void App_BuildView(app_view_state_t *view)
{
    memset(view, 0, sizeof(*view));
    view->screen = App_ViewScreen();
    view->selected_param = (app_param_index_t)s_selected_param;
    view->edit_param = (app_param_index_t)s_edit_index;
    view->params = *AppParams_Get();
    if (s_state == APP_STATE_MENU)
    {
        view->battery_decivolts = (uint16_t)(s_battery_mv / 100U);
        view->battery_low = s_battery_mv < APP_BATTERY_LOW_MV;
    }

    if (s_state == APP_STATE_EDIT)
    {
        view->edit_old = s_edit_original_params;
        view->edit_new = s_edit_params;
    }
}

static void App_UpdateView(bool force)
{
    app_view_state_t next;

    App_BuildView(&next);
    if (force || !s_view_valid || memcmp(&next, &s_view, sizeof(next)) != 0)
    {
        memcpy(&s_view, &next, sizeof(s_view));
        s_view_valid = true;
        AppView_Render(&s_view);
    }
}

void AppCore_Init(uint32_t now, const app_input_t *input)
{
    AppParams_Init();
    AppMotion_Init();

    App_ButtonInit(&s_up, input->up_pressed, now);
    App_ButtonInit(&s_down, input->down_pressed, now);
    App_ButtonInit(&s_trig, input->trig_pressed, now);
    App_ButtonInit(&s_origin, input->origin_active, now);
    App_ButtonInit(&s_foot, input->foot_pressed, now);

    s_state = APP_STATE_MANUAL;
    s_homed = false;
    s_battery_mv = input->battery_mv;
    s_selected_param = APP_PARAM_DOWN_SPEED_PPS;
    s_weld_phase = APP_WELD_NONE;
    s_edit_index = APP_PARAM_DOWN_SPEED_PPS;
    memset(&s_edit_params, 0, sizeof(s_edit_params));
    memset(&s_edit_original_params, 0, sizeof(s_edit_original_params));
    App_ResetEdit();
    PlatformOc_Set(false);

    s_view_valid = false;
    App_UpdateView(true);
}

void AppCore_Process(uint32_t now, const app_input_t *input)
{
    app_state_t state_before;

    s_battery_mv = input->battery_mv;
    App_UpdateInputs(now, input);

    state_before = s_state;
    if (s_state == APP_STATE_HOMING)
    {
        App_ProcessHoming(now);
    }
    else if (s_state == APP_STATE_WELD)
    {
        App_ProcessWeld(now);
    }
    else if (s_state == APP_STATE_EDIT)
    {
        App_ProcessEdit();
    }

    if (s_state != state_before)
    {
        App_UpdateHistory();
        App_UpdateView(false);
        return;
    }

    if (s_state == APP_STATE_LOW_VOLTAGE || s_state == APP_STATE_ERROR)
    {
        bool exited = App_AnyButtonPressed();

        if (exited)
        {
            App_ExitNotice();
        }
        App_UpdateHistory();
        if (exited)
        {
            App_UpdateView(false);
        }
        return;
    }

    if (s_state == APP_STATE_HOMING || s_state == APP_STATE_WELD)
    {
        App_UpdateHistory();
        return;
    }

    if (s_state == APP_STATE_MANUAL)
    {
        App_ProcessManualControls(now);
    }
    else if (s_state == APP_STATE_MENU)
    {
        App_ProcessMenuControls();
    }
    else if (s_state == APP_STATE_EDIT)
    {
        App_ProcessEditControls(now);
    }

    state_before = s_state;
    App_ProcessTrig(now);
    if (s_state == APP_STATE_MENU && state_before == APP_STATE_MENU)
    {
        App_ProcessFoot(now);
    }

    App_UpdateHistory();
    App_UpdateView(false);
}

void AppCore_OnPulse(void)
{
    AppMotion_OnPulse();
}

void AppCore_GetView(app_view_state_t *view)
{
    *view = s_view;
}

void AppCore_GetStatus(app_core_status_t *status)
{
    memset(status, 0, sizeof(*status));
    status->state = s_state;
    status->homed = s_homed;
    status->selected_param = (app_param_index_t)s_selected_param;
    status->edit_param = (app_param_index_t)s_edit_index;
    status->position = AppMotion_GetPosition();
    status->moving = AppMotion_IsMoving();
    status->jogging = AppMotion_IsJogging();
    status->battery_mv = s_battery_mv;
    status->battery_low = s_battery_mv < APP_BATTERY_LOW_MV;
    status->weld_phase = s_weld_phase;
}
