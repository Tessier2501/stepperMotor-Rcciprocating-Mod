#include "ui_text.h"
#include "ui_font_prominent_cjk.h"
#include "ui_font_regular_cjk.h"
#include "ui_font_regular_latin.h"

#include <stdbool.h>
#include <string.h>

_Static_assert(UI_FONT_REGULAR_CJK_BPP == 2,
               "regular CJK font must be 2bpp");
_Static_assert(UI_FONT_REGULAR_LATIN_BPP == 1,
               "regular Latin font must be 1bpp");
_Static_assert(UI_FONT_PROMINENT_CJK_BPP == 2,
               "prominent CJK font must be 2bpp");

#define UI_TEXT_MAX_WIDTH   320U
#define UI_TEXT_MAX_HEIGHT  40U
#define UI_TEXT_ROW_BYTES \
    ((((UI_TEXT_MAX_WIDTH + 2U) * 2U) + 7U) / 8U)
#define UI_TEXT_BUFFER_BYTES (UI_TEXT_ROW_BYTES * UI_TEXT_MAX_HEIGHT)

typedef struct
{
    uint16_t count;
    uint8_t height;
    uint8_t baseline;
    uint8_t bpp;
    const uint16_t *codepoints;
    const uint8_t *widths;
    const uint8_t *advances;
    const uint16_t *offsets;
    const uint8_t *bitmaps;
} ui_font_t;

typedef struct
{
    const ui_font_t *font;
    const uint8_t *data;
    uint8_t width;
    uint8_t advance;
} ui_glyph_t;

static const ui_font_t s_regular_cjk = {
    UI_FONT_REGULAR_CJK_COUNT,
    UI_FONT_REGULAR_CJK_HEIGHT,
    UI_FONT_REGULAR_CJK_BASELINE,
    UI_FONT_REGULAR_CJK_BPP,
    ui_font_regular_cjk_codepoints,
    ui_font_regular_cjk_widths,
    ui_font_regular_cjk_advances,
    ui_font_regular_cjk_offsets,
    ui_font_regular_cjk_bitmaps
};

static const ui_font_t s_regular_latin = {
    UI_FONT_REGULAR_LATIN_COUNT,
    UI_FONT_REGULAR_LATIN_HEIGHT,
    UI_FONT_REGULAR_LATIN_BASELINE,
    UI_FONT_REGULAR_LATIN_BPP,
    ui_font_regular_latin_codepoints,
    ui_font_regular_latin_widths,
    ui_font_regular_latin_advances,
    ui_font_regular_latin_offsets,
    ui_font_regular_latin_bitmaps
};

static const ui_font_t s_prominent_cjk = {
    UI_FONT_PROMINENT_CJK_COUNT,
    UI_FONT_PROMINENT_CJK_HEIGHT,
    UI_FONT_PROMINENT_CJK_BASELINE,
    UI_FONT_PROMINENT_CJK_BPP,
    ui_font_prominent_cjk_codepoints,
    ui_font_prominent_cjk_widths,
    ui_font_prominent_cjk_advances,
    ui_font_prominent_cjk_offsets,
    ui_font_prominent_cjk_bitmaps
};

static uint8_t s_line_buffer[UI_TEXT_BUFFER_BYTES];

static uint32_t UiText_DecodeUtf8(const uint8_t **cursor)
{
    const uint8_t *p = *cursor;
    uint32_t value;

    if (p[0] < 0x80U)
    {
        *cursor = p + 1U;
        return p[0];
    }
    if ((p[0] & 0xE0U) == 0xC0U && p[1] != 0U &&
        (p[1] & 0xC0U) == 0x80U)
    {
        value = ((uint32_t)(p[0] & 0x1FU) << 6U) |
                (uint32_t)(p[1] & 0x3FU);
        *cursor = p + 2U;
        return value;
    }
    if ((p[0] & 0xF0U) == 0xE0U && p[1] != 0U && p[2] != 0U &&
        (p[1] & 0xC0U) == 0x80U && (p[2] & 0xC0U) == 0x80U)
    {
        value = ((uint32_t)(p[0] & 0x0FU) << 12U) |
                ((uint32_t)(p[1] & 0x3FU) << 6U) |
                (uint32_t)(p[2] & 0x3FU);
        *cursor = p + 3U;
        return value;
    }
    if ((p[0] & 0xF8U) == 0xF0U && p[1] != 0U && p[2] != 0U && p[3] != 0U &&
        (p[1] & 0xC0U) == 0x80U && (p[2] & 0xC0U) == 0x80U &&
        (p[3] & 0xC0U) == 0x80U)
    {
        value = ((uint32_t)(p[0] & 0x07U) << 18U) |
                ((uint32_t)(p[1] & 0x3FU) << 12U) |
                ((uint32_t)(p[2] & 0x3FU) << 6U) |
                (uint32_t)(p[3] & 0x3FU);
        *cursor = p + 4U;
        return value;
    }
    *cursor = p + 1U;
    return (uint32_t)'?';
}

static bool UiText_FindInFont(const ui_font_t *font, uint32_t codepoint,
                              ui_glyph_t *glyph)
{
    uint16_t low = 0U;
    uint16_t high = font->count;

    while (low < high)
    {
        uint16_t middle = (uint16_t)(low + ((high - low) / 2U));
        uint16_t candidate = font->codepoints[middle];

        if (candidate == codepoint)
        {
            glyph->font = font;
            glyph->data = &font->bitmaps[font->offsets[middle]];
            glyph->width = font->widths[middle];
            glyph->advance = font->advances[middle];
            return true;
        }
        if (candidate < codepoint)
        {
            low = (uint16_t)(middle + 1U);
        }
        else
        {
            high = middle;
        }
    }
    return false;
}

static bool UiText_FindGlyph(uint32_t codepoint, ui_text_style_t style,
                             ui_glyph_t *glyph)
{
    const ui_font_t *latin = &s_regular_latin;
    const ui_font_t *font = (codepoint < 0x80U)
                                ? latin
                                : ((style == UI_TEXT_PROMINENT)
                                       ? &s_prominent_cjk
                                       : &s_regular_cjk);

    if (UiText_FindInFont(font, codepoint, glyph))
    {
        return true;
    }
    if (style == UI_TEXT_PROMINENT && codepoint >= 0x80U &&
        UiText_FindInFont(&s_regular_cjk, codepoint, glyph))
    {
        return true;
    }
    return UiText_FindInFont(latin, (uint32_t)'?', glyph);
}

__attribute__((noinline, noclone))
static uint16_t UiText_Layout(const char *text, ui_text_style_t style,
                              uint8_t *ascent, uint8_t *descent)
{
    const uint8_t *cursor = (const uint8_t *)text;
    uint16_t width = 0U;
    uint8_t top = 0U;
    uint8_t bottom = 0U;

    while (*cursor != 0U)
    {
        ui_glyph_t glyph;
        uint32_t codepoint = UiText_DecodeUtf8(&cursor);

        if (!UiText_FindGlyph(codepoint, style, &glyph))
        {
            continue;
        }
        if (glyph.font->baseline > top)
        {
            top = glyph.font->baseline;
        }
        if ((uint8_t)(glyph.font->height - glyph.font->baseline) > bottom)
        {
            bottom = (uint8_t)(glyph.font->height - glyph.font->baseline);
        }
        width = (uint16_t)(width + glyph.advance);
    }

    *ascent = top;
    *descent = bottom;
    return width;
}

static uint8_t UiText_BlendAlpha(uint8_t current, uint8_t value)
{
    return (value > current) ? value : current;
}

static void UiText_SetPixel(uint16_t row_bytes, uint16_t x, uint16_t y,
                            uint8_t alpha)
{
    uint32_t index = (uint32_t)y * row_bytes + (x >> 2U);
    uint8_t shift = (uint8_t)(6U - ((x & 3U) * 2U));
    uint8_t packed = s_line_buffer[index];
    uint8_t current = (uint8_t)((packed >> shift) & 0x03U);
    uint8_t mask = (uint8_t)(0x03U << shift);

    alpha = UiText_BlendAlpha(current, alpha);
    s_line_buffer[index] = (uint8_t)((packed & ~mask) | (alpha << shift));
}

static void UiText_DrawGlyph(const ui_glyph_t *glyph, uint16_t x, uint16_t y,
                             uint16_t line_row_bytes)
{
    uint16_t row_bytes =
        (uint16_t)(((uint32_t)glyph->width * glyph->font->bpp + 7U) / 8U);
    const uint8_t *pixels = glyph->data;

    for (uint8_t row = 0U; row < glyph->font->height; row++)
    {
        const uint8_t *row_data = &pixels[(uint32_t)row * row_bytes];
        for (uint16_t column = 0U; column < glyph->width; column++)
        {
            uint8_t alpha;
            if (glyph->font->bpp == 1U)
            {
                alpha = ((row_data[column >> 3U] &
                          (uint8_t)(1U << (7U - (column & 7U)))) != 0U)
                            ? 3U
                            : 0U;
            }
            else
            {
                uint8_t shift = (uint8_t)(6U - ((column & 3U) * 2U));
                alpha = (uint8_t)((row_data[column >> 2U] >> shift) & 0x03U);
            }
            if (alpha != 0U)
            {
                UiText_SetPixel(line_row_bytes, (uint16_t)(x + column),
                                (uint16_t)(y + row), alpha);
            }
        }
    }
}

static bool UiText_Prepare(const char *text, ui_text_style_t style,
                           uint16_t *width, uint16_t *render_width,
                           uint8_t *height, uint8_t *ascent)
{
    uint8_t descent;
    uint8_t top;
    uint8_t bottom;

    *width = UiText_Layout(text, style, &top, &descent);
    bottom = (uint8_t)(top + descent);
    if (*width > UI_TEXT_MAX_WIDTH || bottom > UI_TEXT_MAX_HEIGHT)
    {
        return false;
    }

    *render_width = (uint16_t)(*width + 2U);
    *height = bottom;
    *ascent = top;
    memset(s_line_buffer, 0, (((*render_width * 2U) + 7U) / 8U) * *height);

    const uint8_t *cursor = (const uint8_t *)text;
    uint16_t x = 0U;
    while (*cursor != 0U)
    {
        ui_glyph_t glyph;
        uint32_t codepoint = UiText_DecodeUtf8(&cursor);

        if (!UiText_FindGlyph(codepoint, style, &glyph))
        {
            continue;
        }
        UiText_DrawGlyph(&glyph, x, (uint16_t)(*ascent - glyph.font->baseline),
                         (uint16_t)(((*render_width * 2U) + 7U) / 8U));
        x = (uint16_t)(x + glyph.advance);
    }
    return true;
}

uint16_t UiText_Measure(const char *text, ui_text_style_t style)
{
    uint8_t ascent;
    uint8_t descent;

    return UiText_Layout(text, style, &ascent, &descent);
}

static void UiText_RenderAt(int16_t x, int16_t baseline, const char *text,
                            ui_text_style_t style, app_color_t foreground,
                            app_color_t background)
{
    uint16_t width;
    uint16_t render_width;
    uint8_t height;
    uint8_t ascent;

    if (!UiText_Prepare(text, style, &width, &render_width, &height, &ascent))
    {
        return;
    }
    (void)width;
    PlatformDisplay_DrawBitmap2(x, (int16_t)(baseline - ascent),
                                render_width, height, s_line_buffer,
                                foreground, background);
}

void UiText_Draw(int16_t x, int16_t baseline, const char *text,
                 ui_text_style_t style, app_color_t foreground,
                 app_color_t background)
{
    UiText_RenderAt(x, baseline, text, style, foreground, background);
}

void UiText_DrawRight(int16_t right, int16_t baseline, const char *text,
                      ui_text_style_t style, app_color_t foreground,
                      app_color_t background)
{
    uint8_t ascent;
    uint8_t descent;
    uint16_t width = UiText_Layout(text, style, &ascent, &descent);

    UiText_RenderAt((int16_t)(right - width), baseline, text, style,
                    foreground, background);
}

void UiText_DrawCentered(int16_t center_x, int16_t center_y, const char *text,
                         ui_text_style_t style, app_color_t foreground,
                         app_color_t background)
{
    uint8_t ascent;
    uint8_t descent;
    uint16_t width = UiText_Layout(text, style, &ascent, &descent);
    int16_t baseline = (int16_t)(center_y -
                                 (((int16_t)-ascent + descent) / 2));

    UiText_RenderAt((int16_t)(center_x - (width / 2)), baseline, text, style,
                    foreground, background);
}
