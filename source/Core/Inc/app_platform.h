#ifndef APP_PLATFORM_H
#define APP_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_motion.h"
#include "app_params.h"

#define APP_DISPLAY_WIDTH  320U
#define APP_DISPLAY_HEIGHT 172U

typedef enum
{
    APP_COLOR_BLACK = 0x0000,
    APP_COLOR_WHITE = 0xFFFF,
    APP_COLOR_RED = 0xF800,
    APP_COLOR_DARK_RED = 0xC000,
    APP_COLOR_GREEN = 0x07E0,
    APP_COLOR_BLUE = 0x001F,
    APP_COLOR_YELLOW = 0xFFE0,
    APP_COLOR_CYAN = 0x059E
} app_color_t;

bool Platform_Init(void);
bool PlatformMotor_IsEnabled(void);

void PlatformDisplay_FillRect(int16_t x, int16_t y, uint16_t width,
                              uint16_t height, app_color_t color);
void PlatformDisplay_DrawBitmap(int16_t x, int16_t y, uint16_t width,
                                uint16_t height, const uint8_t *bits,
                                app_color_t foreground, app_color_t background);
void PlatformDisplay_DrawBitmap2(int16_t x, int16_t y, uint16_t width,
                                 uint16_t height, const uint8_t *bits,
                                 app_color_t foreground, app_color_t background);
void PlatformDisplay_Present(void);

bool PlatformStorage_Load(app_params_t *params);
bool PlatformStorage_Save(const app_params_t *params);

bool PlatformMotion_Start(uint8_t axis, app_motion_dir_t direction,
                          uint32_t period_ticks);
void PlatformMotion_SetPeriod(uint8_t axis, uint32_t period_ticks);
void PlatformMotion_Stop(uint8_t axis);
bool PlatformMotion_StepIsLow(uint8_t axis);
void PlatformOc_Set(bool active);

uint32_t PlatformIrqSave(void);
void PlatformIrqRestore(uint32_t state);

#endif