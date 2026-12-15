#include "ui_controller.h"
#include <stddef.h>

typedef struct
{
    ui_page_t page;
    ui_fault_reason_t fault_reason;
    app_state_t core_state;
    uint8_t software_count;
    uint8_t hardware_count;
    uint8_t software_index;
    uint8_t hardware_index;
    int16_t edit_step;
    bool hardware_dirty;
    ui_controller_action_t pending_action;
} ui_controller_t;

static ui_controller_t s_controller;

static uint8_t UiController_Wrap(int16_t value, uint8_t count)
{
    if (count == 0U)
    {
        return 0U;
    }
    while (value < 0)
    {
        value = (int16_t)(value + count);
    }
    return (uint8_t)(value % count);
}

static void UiController_SetCorePage(app_state_t state)
{
    switch (state)
    {
        case APP_STATE_MANUAL:
            s_controller.page = UI_PAGE_MANUAL;
            break;
        case APP_STATE_HOMING:
            s_controller.page = UI_PAGE_HOMING;
            break;
        case APP_STATE_READY:
            s_controller.page = UI_PAGE_READY;
            break;
        case APP_STATE_WELDING:
            s_controller.page = UI_PAGE_WELDING;
            break;
        case APP_STATE_VOLTAGE_FAULT:
            s_controller.page = UI_PAGE_VOLTAGE_FAULT;
            break;
        case APP_STATE_HOMING_FAULT:
            s_controller.page = UI_PAGE_MOTION_FAULT;
            break;
        default:
            s_controller.page = UI_PAGE_MOTION_FAULT;
            break;
    }
}

void UiController_Init(const app_core_status_t *status,
                       uint8_t software_count, uint8_t hardware_count)
{
    s_controller.software_count = software_count;
    s_controller.hardware_count = hardware_count;
    s_controller.software_index = 0U;
    s_controller.hardware_index = 0U;
    s_controller.edit_step = 0;
    s_controller.hardware_dirty = false;
    s_controller.pending_action = UI_ACTION_NONE;
    s_controller.core_state = status->state;
    s_controller.fault_reason = UI_FAULT_HOMING;
    UiController_SetCorePage(status->state);
}

void UiController_Sync(const app_core_status_t *status)
{
    if (status->state == s_controller.core_state)
    {
        return;
    }
    if (status->state == APP_STATE_HOMING_FAULT)
    {
        s_controller.fault_reason =
            (s_controller.core_state == APP_STATE_HOMING)
                ? UI_FAULT_HOMING
                : UI_FAULT_MOTION;
    }
    s_controller.core_state = status->state;
    s_controller.edit_step = 0;
    s_controller.pending_action = UI_ACTION_NONE;
    UiController_SetCorePage(status->state);
    s_controller.hardware_dirty = false;
}

static void UiController_Select(uint8_t *index, uint8_t count, int8_t delta)
{
    *index = UiController_Wrap((int16_t)((int16_t)*index + delta), count);
}

static void UiController_EditStep(int8_t delta)
{
    if (delta > 0 && s_controller.edit_step < INT16_MAX)
    {
        s_controller.edit_step++;
    }
    else if (delta < 0 && s_controller.edit_step > INT16_MIN)
    {
        s_controller.edit_step--;
    }
}

bool UiController_HandleInput(const ui_input_event_t *event)
{
    if (event == NULL ||
        s_controller.pending_action != UI_ACTION_NONE)
    {
        return false;
    }

    switch (s_controller.page)
    {
        case UI_PAGE_READY:
            if (event->type == UI_INPUT_EVENT_SHORT)
            {
                if (event->key == UI_KEY_UP)
                {
                    UiController_Select(&s_controller.software_index,
                                        s_controller.software_count, -1);
                    return true;
                }
                if (event->key == UI_KEY_DOWN)
                {
                    UiController_Select(&s_controller.software_index,
                                        s_controller.software_count, 1);
                    return true;
                }
                if (event->key == UI_KEY_OK)
                {
                    s_controller.edit_step = 0;
                    s_controller.page = UI_PAGE_SETTINGS;
                    return true;
                }
            }
            if (event->type == UI_INPUT_EVENT_VERY_LONG &&
                event->key == UI_KEY_OK)
            {
                s_controller.hardware_index = 0U;
                s_controller.hardware_dirty = false;
                s_controller.page = UI_PAGE_HARDWARE_STANDBY;
                return true;
            }
            break;

        case UI_PAGE_SETTINGS:
            if ((event->type == UI_INPUT_EVENT_SHORT ||
                 event->type == UI_INPUT_EVENT_REPEAT) &&
                event->key == UI_KEY_UP)
            {
                UiController_EditStep(1);
                return true;
            }
            if ((event->type == UI_INPUT_EVENT_SHORT ||
                 event->type == UI_INPUT_EVENT_REPEAT) &&
                event->key == UI_KEY_DOWN)
            {
                UiController_EditStep(-1);
                return true;
            }
            if (event->type == UI_INPUT_EVENT_SHORT && event->key == UI_KEY_OK)
            {
                s_controller.pending_action = UI_ACTION_SAVE_SOFTWARE;
                return true;
            }
            break;

        case UI_PAGE_HARDWARE_STANDBY:
            if (event->type == UI_INPUT_EVENT_SHORT)
            {
                if (event->key == UI_KEY_UP)
                {
                    UiController_Select(&s_controller.hardware_index,
                                        s_controller.hardware_count, -1);
                    return true;
                }
                if (event->key == UI_KEY_DOWN)
                {
                    UiController_Select(&s_controller.hardware_index,
                                        s_controller.hardware_count, 1);
                    return true;
                }
                if (event->key == UI_KEY_OK)
                {
                    s_controller.edit_step = 0;
                    s_controller.page = UI_PAGE_HARDWARE_SETTINGS;
                    return true;
                }
            }
            if (event->type == UI_INPUT_EVENT_VERY_LONG &&
                event->key == UI_KEY_OK)
            {
                if (s_controller.hardware_dirty)
                {
                    s_controller.pending_action =
                        UI_ACTION_SAVE_HARDWARE_TO_MANUAL;
                }
                else
                {
                    s_controller.page = UI_PAGE_READY;
                }
                return true;
            }
            break;

        case UI_PAGE_HARDWARE_SETTINGS:
            if ((event->type == UI_INPUT_EVENT_SHORT ||
                 event->type == UI_INPUT_EVENT_REPEAT) &&
                event->key == UI_KEY_UP)
            {
                UiController_EditStep(1);
                return true;
            }
            if ((event->type == UI_INPUT_EVENT_SHORT ||
                 event->type == UI_INPUT_EVENT_REPEAT) &&
                event->key == UI_KEY_DOWN)
            {
                UiController_EditStep(-1);
                return true;
            }
            if (event->type == UI_INPUT_EVENT_SHORT && event->key == UI_KEY_OK)
            {
                s_controller.pending_action = UI_ACTION_STAGE_HARDWARE;
                return true;
            }
            break;

        default:
            break;
    }
    return false;
}

bool UiController_TakeAction(ui_controller_action_t *action)
{
    if (action == NULL || s_controller.pending_action == UI_ACTION_NONE)
    {
        return false;
    }
    *action = s_controller.pending_action;
    s_controller.pending_action = UI_ACTION_NONE;
    return true;
}

bool UiController_HasPendingAction(void)
{
    return s_controller.pending_action != UI_ACTION_NONE;
}

void UiController_ActionComplete(ui_controller_action_t action, bool success)
{
    switch (action)
    {
        case UI_ACTION_SAVE_SOFTWARE:
            if (success)
            {
                s_controller.edit_step = 0;
                s_controller.page = UI_PAGE_READY;
            }
            break;
        case UI_ACTION_STAGE_HARDWARE:
            if (success)
            {
                s_controller.edit_step = 0;
                s_controller.page = UI_PAGE_HARDWARE_STANDBY;
            }
            break;
        case UI_ACTION_SAVE_HARDWARE_TO_MANUAL:
            if (success)
            {
                s_controller.hardware_dirty = false;
                s_controller.page = UI_PAGE_MANUAL;
            }
            break;
        case UI_ACTION_NONE:
        default:
            break;
    }
}

void UiController_SetHardwareDirty(bool dirty)
{
    s_controller.hardware_dirty = dirty;
}

ui_page_t UiController_GetPage(void)
{
    return s_controller.page;
}

ui_fault_reason_t UiController_GetFaultReason(void)
{
    return s_controller.fault_reason;
}

uint8_t UiController_GetSoftwareIndex(void)
{
    return s_controller.software_index;
}

uint8_t UiController_GetHardwareIndex(void)
{
    return s_controller.hardware_index;
}

int16_t UiController_GetEditStep(void)
{
    return s_controller.edit_step;
}

bool UiController_IsHardwareDirty(void)
{
    return s_controller.hardware_dirty;
}

bool UiController_AllowsFoot(void)
{
    return s_controller.page == UI_PAGE_READY;
}
