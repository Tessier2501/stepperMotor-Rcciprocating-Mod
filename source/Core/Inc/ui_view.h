#ifndef UI_VIEW_H
#define UI_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#include "app_core.h"
#include "app_params.h"
#include "ui_controller.h"

typedef struct
{
    ui_page_t page;
    ui_fault_reason_t fault_reason;
    uint16_t vbus_mv;
    app_voltage_condition_t voltage_condition;
    const app_params_t *params;
    const app_params_t *draft_params;
    uint8_t software_index;
    uint8_t hardware_index;
} ui_view_model_t;

void UiView_Render(const ui_view_model_t *model);
bool UiView_Update(const ui_view_model_t *model);
void UiView_Invalidate(void);

#endif
