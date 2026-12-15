#ifndef UI_EDIT_H
#define UI_EDIT_H

#include <stdbool.h>
#include <stdint.h>

#include "app_params.h"

bool UiEdit_BeginSoftware(const app_params_t *params);
bool UiEdit_BeginHardware(const app_params_t *params);
void UiEdit_ApplySoftwareSteps(uint8_t param, int32_t steps);
void UiEdit_ApplyHardwareSteps(uint8_t param, int32_t steps);
bool UiEdit_SoftwareValid(void);
bool UiEdit_HardwareValid(void);
bool UiEdit_HardwareDirty(void);
bool UiEdit_IsHardwareActive(void);
bool UiEdit_CommitSoftware(void);
bool UiEdit_CommitHardware(void);
const app_params_t *UiEdit_GetDraft(void);
void UiEdit_Reset(void);

#endif
