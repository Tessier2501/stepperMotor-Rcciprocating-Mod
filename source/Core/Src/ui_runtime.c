#include "ui_runtime.h"
#include "ui_controller.h"
#include "ui_edit.h"
#include "ui_input.h"
#include "ui_param.h"
#include "ui_session.h"
#include "ui_view.h"
#include <stddef.h>

static ui_page_t s_page;
static int16_t s_applied_edit_step;

static void UiRuntime_UpdateRepeat(void)
{
    if (s_page == UI_PAGE_SETTINGS)
    {
        uint8_t index = UiController_GetSoftwareIndex();

        UiInput_SetRepeatMs((index == UI_SOFTWARE_BOTTOM_POS ||
                             index == UI_SOFTWARE_TOP_POS)
                                ? 50U
                                : 100U);
    }
    else
    {
        UiInput_SetRepeatMs(100U);
    }
}

static void UiRuntime_HandlePageChange(ui_page_t previous, ui_page_t current,
                                       const app_params_t *params)
{
    if (current == UI_PAGE_SETTINGS && previous != UI_PAGE_SETTINGS)
    {
        if (UiEdit_BeginSoftware(params))
        {
            s_applied_edit_step = 0;
        }
    }
    else if (current == UI_PAGE_HARDWARE_STANDBY &&
             previous == UI_PAGE_READY)
    {
        if (UiEdit_BeginHardware(params))
        {
            s_applied_edit_step = 0;
        }
    }
    else if (current == UI_PAGE_HARDWARE_SETTINGS &&
             previous != UI_PAGE_HARDWARE_SETTINGS &&
             !UiEdit_IsHardwareActive())
    {
        if (UiEdit_BeginHardware(params))
        {
            s_applied_edit_step = 0;
        }
    }

    if (current != UI_PAGE_SETTINGS && current != UI_PAGE_HARDWARE_SETTINGS)
    {
        s_applied_edit_step = 0;
    }
    if (current != UI_PAGE_SETTINGS &&
        current != UI_PAGE_HARDWARE_STANDBY &&
        current != UI_PAGE_HARDWARE_SETTINGS)
    {
        UiEdit_Reset();
    }
    s_page = current;
    UiRuntime_UpdateRepeat();
}

static bool UiRuntime_IsPositionIndex(uint8_t index)
{
    return index == UI_SOFTWARE_BOTTOM_POS || index == UI_SOFTWARE_TOP_POS;
}

static int16_t UiRuntime_DraftPosition(const app_params_t *draft, uint8_t index)
{
    return (index == UI_SOFTWARE_BOTTOM_POS) ? draft->bottom_pos_mm_x10
                                             : draft->top_pos_mm_x10;
}

static void UiRuntime_ApplyEditStep(void)
{
    int16_t current_step = UiController_GetEditStep();
    int32_t delta = (int32_t)current_step - (int32_t)s_applied_edit_step;

    if (s_page == UI_PAGE_SETTINGS && delta != 0)
    {
        uint8_t index = UiController_GetSoftwareIndex();
        const app_params_t *draft = UiEdit_GetDraft();
        bool preview = draft != NULL && UiRuntime_IsPositionIndex(index);
        int16_t previous_position =
            preview ? UiRuntime_DraftPosition(draft, index) : 0;

        UiEdit_ApplySoftwareSteps(index, delta);
        s_applied_edit_step = current_step;

        draft = UiEdit_GetDraft();
        if (preview && UiEdit_SoftwareValid() && draft != NULL)
        {
            int16_t target_mm_x10 = UiRuntime_DraftPosition(draft, index);

            if (target_mm_x10 != previous_position)
            {
                int32_t target_p = AppUnits_MmX10ToPulses(
                    &draft->hardware.motor_1, draft->hardware.lead_mm_x100,
                    target_mm_x10);
                (void)AppCore_PreviewPosition(target_p);
            }
        }
    }
    else if (s_page == UI_PAGE_HARDWARE_SETTINGS && delta != 0)
    {
        UiEdit_ApplyHardwareSteps(UiController_GetHardwareIndex(), delta);
        s_applied_edit_step = current_step;
        UiController_SetHardwareDirty(UiEdit_HardwareDirty());
    }
}

static void UiRuntime_HandleAction(const app_params_t *params)
{
    ui_controller_action_t action;
    app_core_status_t live_status;
    ui_page_t page_before = s_page;
    bool success = false;

    if (!UiController_HasPendingAction())
    {
        return;
    }
    AppCore_GetStatus(&live_status);
    if (live_status.moving)
    {
        return;
    }
    if (!UiController_TakeAction(&action))
    {
        return;
    }
    switch (action)
    {
        case UI_ACTION_SAVE_SOFTWARE:
            success = UiEdit_CommitSoftware();
            break;
        case UI_ACTION_STAGE_HARDWARE:
            success = UiEdit_HardwareValid();
            if (success)
            {
                UiController_SetHardwareDirty(UiEdit_HardwareDirty());
            }
            break;
        case UI_ACTION_SAVE_HARDWARE_TO_MANUAL:
            success = UiEdit_CommitHardware();
            if (success)
            {
                AppCore_EnterManual();
            }
            break;
        case UI_ACTION_NONE:
        default:
            break;
    }

    UiController_ActionComplete(action, success);
    if (UiController_GetPage() != page_before)
    {
        UiRuntime_HandlePageChange(page_before, UiController_GetPage(), params);
    }
}

void UiRuntime_Init(uint32_t now_ms, bool up, bool down, bool ok,
                    const app_core_status_t *status)
{
    UiEdit_Reset();
    UiSession_Init(now_ms, up, down, ok, status,
                   (uint8_t)UI_SOFTWARE_PARAM_COUNT,
                   (uint8_t)UI_HARDWARE_PARAM_COUNT);
    s_page = UiController_GetPage();
    s_applied_edit_step = 0;
    UiRuntime_UpdateRepeat();
    UiView_Invalidate();
}

void UiRuntime_Process(uint32_t now_ms, bool up, bool down, bool ok,
                       const app_core_status_t *status,
                       const app_params_t *params)
{
    ui_view_model_t model;
    ui_page_t previous;

    previous = s_page;
    UiSession_Update(now_ms, up, down, ok, status);
    if (UiController_GetPage() != previous)
    {
        UiRuntime_HandlePageChange(previous, UiController_GetPage(), params);
    }
    UiRuntime_ApplyEditStep();
    UiRuntime_HandleAction(params);

    model.page = s_page;
    model.fault_reason = UiController_GetFaultReason();
    model.vbus_mv = status->vbus_mv;
    model.voltage_condition = status->voltage_condition;
    model.params = params;
    model.draft_params = NULL;
    if (s_page == UI_PAGE_SETTINGS ||
        s_page == UI_PAGE_HARDWARE_SETTINGS ||
        s_page == UI_PAGE_HARDWARE_STANDBY)
    {
        model.draft_params = UiEdit_GetDraft();
    }
    model.software_index = UiController_GetSoftwareIndex();
    model.hardware_index = UiController_GetHardwareIndex();
    (void)UiView_Update(&model);
}

bool UiRuntime_AllowsFoot(void)
{
    return UiController_AllowsFoot();
}

ui_page_t UiRuntime_GetPage(void)
{
    return s_page;
}

uint8_t UiRuntime_GetSoftwareIndex(void)
{
    return UiController_GetSoftwareIndex();
}

uint8_t UiRuntime_GetHardwareIndex(void)
{
    return UiController_GetHardwareIndex();
}

int16_t UiRuntime_GetEditStep(void)
{
    return UiController_GetEditStep();
}

bool UiRuntime_GetHardwareDirty(void)
{
    return UiController_IsHardwareDirty();
}

bool UiRuntime_GetDraftActive(void)
{
    return UiEdit_GetDraft() != NULL;
}

void UiRuntime_Invalidate(void)
{
    UiView_Invalidate();
}
