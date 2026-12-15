#ifndef UI_RUNTIME_H
#define UI_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

#include "app_core.h"
#include "app_params.h"
#include "ui_controller.h"

void UiRuntime_Init(uint32_t now_ms, bool up, bool down, bool ok,
                    const app_core_status_t *status);
void UiRuntime_Process(uint32_t now_ms, bool up, bool down, bool ok,
                       const app_core_status_t *status,
                       const app_params_t *params);
bool UiRuntime_AllowsFoot(void);
ui_page_t UiRuntime_GetPage(void);
uint8_t UiRuntime_GetSoftwareIndex(void);
uint8_t UiRuntime_GetHardwareIndex(void);
int16_t UiRuntime_GetEditStep(void);
bool UiRuntime_GetHardwareDirty(void);
bool UiRuntime_GetDraftActive(void);
void UiRuntime_Invalidate(void);

#endif
