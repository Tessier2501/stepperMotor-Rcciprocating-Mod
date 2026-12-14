#include "ui_draw.h"
#include "ui_text.h"

#define UI_FRAME_RADIUS 8U
#define UI_FRAME_BORDER 2U

static const uint8_t s_corner_tl[UI_FRAME_RADIUS] = {
    0xE0, 0xF0, 0x3C, 0x0C, 0x06, 0x07, 0x03, 0x03
};
static const uint8_t s_corner_tr[UI_FRAME_RADIUS] = {
    0x07, 0x0F, 0x3C, 0x30, 0x60, 0xE0, 0xC0, 0xC0
};
static const uint8_t s_corner_bl[UI_FRAME_RADIUS] = {
    0x03, 0x03, 0x07, 0x06, 0x0C, 0x3C, 0xF0, 0xE0
};
static const uint8_t s_corner_br[UI_FRAME_RADIUS] = {
    0xC0, 0xC0, 0xE0, 0x60, 0x30, 0x3C, 0x0F, 0x07
};
static const uint8_t s_icon_up_down[36] = {
    0x80, 0x00, 0x40, 0x01, 0x20, 0x02, 0x10, 0x04,
    0x08, 0x08, 0x04, 0x10, 0xFE, 0x3F, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xFE, 0x3F, 0x04, 0x10, 0x08, 0x08, 0x10, 0x04,
    0x20, 0x02, 0x40, 0x01
};
static const uint8_t s_icon_ok[32] = {
    0xE0, 0x07, 0x10, 0x08, 0x0C, 0x30, 0x04, 0x20,
    0x02, 0x40, 0x01, 0x80, 0x81, 0x81, 0xC1, 0x83,
    0xC1, 0x83, 0x81, 0x81, 0x01, 0x80, 0x02, 0x40,
    0x04, 0x20, 0x0C, 0x30, 0x10, 0x08, 0xE0, 0x07
};

void UiDraw_Header(const char *title, const char *value,
                   app_color_t background)
{
    app_color_t foreground = (background == APP_COLOR_DARK_RED)
                                 ? APP_COLOR_WHITE
                                 : APP_COLOR_BLACK;

    PlatformDisplay_FillRect(0, 0, APP_DISPLAY_WIDTH, 32, background);
    UiText_Draw(16, 25, title, UI_TEXT_REGULAR, foreground, background);
    UiText_DrawRight(APP_DISPLAY_WIDTH - 16, 25, value, UI_TEXT_REGULAR,
                     foreground, background);
}

void UiDraw_Frame(int16_t x, int16_t y, uint16_t width, uint16_t height)
{
    if (width < (2U * UI_FRAME_RADIUS) || height < (2U * UI_FRAME_RADIUS))
    {
        PlatformDisplay_FillRect(x, y, width, UI_FRAME_BORDER, APP_COLOR_WHITE);
        PlatformDisplay_FillRect(x, (int16_t)(y + height - UI_FRAME_BORDER),
                                 width, UI_FRAME_BORDER, APP_COLOR_WHITE);
        PlatformDisplay_FillRect(x, y, UI_FRAME_BORDER, height, APP_COLOR_WHITE);
        PlatformDisplay_FillRect((int16_t)(x + width - UI_FRAME_BORDER), y,
                                 UI_FRAME_BORDER, height, APP_COLOR_WHITE);
        return;
    }

    PlatformDisplay_DrawBitmap(x, y, UI_FRAME_RADIUS, UI_FRAME_RADIUS,
                               s_corner_tl, APP_COLOR_WHITE, APP_COLOR_BLACK);
    PlatformDisplay_DrawBitmap((int16_t)(x + width - UI_FRAME_RADIUS), y,
                               UI_FRAME_RADIUS, UI_FRAME_RADIUS,
                               s_corner_tr, APP_COLOR_WHITE, APP_COLOR_BLACK);
    PlatformDisplay_DrawBitmap(x, (int16_t)(y + height - UI_FRAME_RADIUS),
                               UI_FRAME_RADIUS, UI_FRAME_RADIUS,
                               s_corner_bl, APP_COLOR_WHITE, APP_COLOR_BLACK);
    PlatformDisplay_DrawBitmap((int16_t)(x + width - UI_FRAME_RADIUS),
                               (int16_t)(y + height - UI_FRAME_RADIUS),
                               UI_FRAME_RADIUS, UI_FRAME_RADIUS,
                               s_corner_br, APP_COLOR_WHITE, APP_COLOR_BLACK);

    PlatformDisplay_FillRect((int16_t)(x + UI_FRAME_RADIUS), y,
                             (uint16_t)(width - (2U * UI_FRAME_RADIUS)),
                             UI_FRAME_BORDER, APP_COLOR_WHITE);
    PlatformDisplay_FillRect((int16_t)(x + UI_FRAME_RADIUS),
                             (int16_t)(y + height - UI_FRAME_BORDER),
                             (uint16_t)(width - (2U * UI_FRAME_RADIUS)),
                             UI_FRAME_BORDER, APP_COLOR_WHITE);
    PlatformDisplay_FillRect(x, (int16_t)(y + UI_FRAME_RADIUS),
                             UI_FRAME_BORDER,
                             (uint16_t)(height - (2U * UI_FRAME_RADIUS)),
                             APP_COLOR_WHITE);
    PlatformDisplay_FillRect((int16_t)(x + width - UI_FRAME_BORDER),
                             (int16_t)(y + UI_FRAME_RADIUS),
                             UI_FRAME_BORDER,
                             (uint16_t)(height - (2U * UI_FRAME_RADIUS)),
                             APP_COLOR_WHITE);
}

static void UiDraw_Icon(int16_t x, int16_t center_y, ui_icon_t icon)
{
    if (icon == UI_ICON_UP_DOWN)
    {
        PlatformDisplay_DrawBitmap(x, (int16_t)(center_y - 9), 16, 18,
                                   s_icon_up_down, APP_COLOR_WHITE,
                                   APP_COLOR_BLACK);
    }
    else
    {
        PlatformDisplay_DrawBitmap(x, (int16_t)(center_y - 8), 16, 16,
                                   s_icon_ok, APP_COLOR_WHITE,
                                   APP_COLOR_BLACK);
    }
}

void UiDraw_ActionButton(int16_t x, int16_t y, uint16_t width, uint16_t height,
                         const char *label, ui_icon_t icon)
{
    const uint16_t icon_width = 16U;
    const uint16_t gap = 6U;
    uint16_t label_width = UiText_Measure(label, UI_TEXT_REGULAR);
    uint16_t group_width = (uint16_t)(icon_width + gap + label_width);
    int16_t group_x = (int16_t)(x + ((width - group_width) / 2U));
    int16_t center_y = (int16_t)(y + (height / 2U));

    UiDraw_Frame(x, y, width, height);
    UiDraw_Icon(group_x, center_y, icon);
    UiText_Draw((int16_t)(group_x + icon_width + gap),
                (int16_t)(center_y + 9), label, UI_TEXT_REGULAR,
                APP_COLOR_WHITE, APP_COLOR_BLACK);
}
