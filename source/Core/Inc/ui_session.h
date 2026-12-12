#ifndef UI_SESSION_H
#define UI_SESSION_H

#include <stdbool.h>
#include <stdint.h>

#include "app_core.h"
#include "ui_controller.h"

void UiSession_Init(uint32_t now_ms, bool up, bool down, bool ok,
                    const app_core_status_t *status,
                    uint8_t software_count, uint8_t hardware_count);
void UiSession_Update(uint32_t now_ms, bool up, bool down, bool ok,
                      const app_core_status_t *status);

#endif
