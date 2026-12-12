#ifndef UI_CONTROLLER_H
#define UI_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#include "app_core.h"
#include "ui_input.h"

typedef enum
{
    UI_PAGE_MANUAL = 0,
    UI_PAGE_HOMING,
    UI_PAGE_READY,
    UI_PAGE_SETTINGS,
    UI_PAGE_WELDING,
    UI_PAGE_VOLTAGE_FAULT,
    UI_PAGE_MOTION_FAULT,
    UI_PAGE_HARDWARE_STANDBY,
    UI_PAGE_HARDWARE_SETTINGS
} ui_page_t;

typedef enum
{
    UI_FAULT_HOMING = 0,
    UI_FAULT_MOTION
} ui_fault_reason_t;

typedef enum
{
    UI_ACTION_NONE = 0,
    UI_ACTION_SAVE_SOFTWARE,
    UI_ACTION_STAGE_HARDWARE,
    UI_ACTION_SAVE_HARDWARE_TO_MANUAL
} ui_controller_action_t;

void UiController_Init(const app_core_status_t *status,
                       uint8_t software_count, uint8_t hardware_count);
void UiController_Sync(const app_core_status_t *status);
bool UiController_HandleInput(const ui_input_event_t *event);
bool UiController_TakeAction(ui_controller_action_t *action);
bool UiController_HasPendingAction(void);
void UiController_ActionComplete(ui_controller_action_t action, bool success);
void UiController_SetHardwareDirty(bool dirty);

ui_page_t UiController_GetPage(void);
ui_fault_reason_t UiController_GetFaultReason(void);
uint8_t UiController_GetSoftwareIndex(void);
uint8_t UiController_GetHardwareIndex(void);
int16_t UiController_GetEditStep(void);
bool UiController_IsHardwareDirty(void);
bool UiController_AllowsFoot(void);

#endif
