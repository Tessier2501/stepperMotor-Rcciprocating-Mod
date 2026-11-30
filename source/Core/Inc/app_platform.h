#ifndef APP_PLATFORM_H
#define APP_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#include "app_motion.h"
#include "app_params.h"

typedef enum
{
    UI_COLOR_BLACK = 0x0000,
    UI_COLOR_WHITE = 0xFFFF,
    UI_COLOR_RED = 0xF800,
    UI_COLOR_GREEN = 0x058A
} ui_color_t;

bool Platform_Init(void);

void PlatformDisplay_FillRect(int16_t x, int16_t y, uint8_t width,
                              uint8_t height, ui_color_t color);
void PlatformDisplay_DrawBitmap(int16_t x, int16_t y, uint8_t width,
                                uint8_t height, const uint8_t *bits,
                                ui_color_t foreground, ui_color_t background);
void PlatformDisplay_Present(void);

bool PlatformStorage_Load(app_params_t *params);
bool PlatformStorage_Save(const app_params_t *params);

bool PlatformMotion_Start(app_motion_dir_t direction, uint32_t period_ticks);
void PlatformMotion_SetPeriod(uint32_t period_ticks);
void PlatformMotion_Stop(void);
void PlatformOc_Set(bool active);

uint32_t PlatformIrqSave(void);
void PlatformIrqRestore(uint32_t state);

#endif
