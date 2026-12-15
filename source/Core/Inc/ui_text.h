#ifndef UI_TEXT_H
#define UI_TEXT_H

#include <stdint.h>

#include "app_platform.h"

typedef enum
{
    UI_TEXT_REGULAR = 0,
    UI_TEXT_PROMINENT
} ui_text_style_t;

uint16_t UiText_Measure(const char *text, ui_text_style_t style);
void UiText_Draw(int16_t x, int16_t baseline, const char *text,
                 ui_text_style_t style, app_color_t foreground,
                 app_color_t background);
void UiText_DrawRight(int16_t right, int16_t baseline, const char *text,
                      ui_text_style_t style, app_color_t foreground,
                      app_color_t background);
void UiText_DrawCentered(int16_t center_x, int16_t center_y, const char *text,
                         ui_text_style_t style, app_color_t foreground,
                         app_color_t background);

#endif
