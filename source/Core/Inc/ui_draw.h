#ifndef UI_DRAW_H
#define UI_DRAW_H

#include <stdint.h>

#include "app_platform.h"

typedef enum
{
    UI_ICON_UP_DOWN = 0,
    UI_ICON_OK
} ui_icon_t;

void UiDraw_Header(const char *title, const char *value,
                   app_color_t background);
void UiDraw_Frame(int16_t x, int16_t y, uint16_t width, uint16_t height);
void UiDraw_ActionButton(int16_t x, int16_t y, uint16_t width, uint16_t height,
                         const char *label, ui_icon_t icon);

#endif
