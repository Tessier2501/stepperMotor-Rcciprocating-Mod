#include "ui_session.h"
#include "ui_input.h"

static void UiSession_DrainEvents(void)
{
    ui_input_event_t event;

    while (UiInput_Poll(&event))
    {
        ui_page_t page_before = UiController_GetPage();
        bool action_before = UiController_HasPendingAction();

        (void)UiController_HandleInput(&event);
        if (UiController_GetPage() != page_before ||
            (!action_before && UiController_HasPendingAction()))
        {
            UiInput_CancelHeld();
            break;
        }
    }
}

void UiSession_Init(uint32_t now_ms, bool up, bool down, bool ok,
                    const app_core_status_t *status,
                    uint8_t software_count, uint8_t hardware_count)
{
    UiInput_Init(now_ms, up, down, ok);
    UiController_Init(status, software_count, hardware_count);
}

void UiSession_Update(uint32_t now_ms, bool up, bool down, bool ok,
                      const app_core_status_t *status)
{
    ui_page_t before = UiController_GetPage();

    UiInput_Update(now_ms, up, down, ok);
    UiController_Sync(status);
    if (UiController_GetPage() != before)
    {
        UiInput_CancelHeld();
    }
    else
    {
        UiSession_DrainEvents();
    }
}