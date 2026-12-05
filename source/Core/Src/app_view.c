#include "app_view.h"
#include "app_platform.h"
#include "ui_text.h"

#define VIEW_CENTER_X        80
#define MANUAL_DIVIDER_1     53
#define MANUAL_DIVIDER_2     106
#define MENU_DIVIDER         55
#define MENU_PARAM_X         56
#define MENU_PARAM_WIDTH     104U
#define MENU_PARAM_CENTER_X  107
#define MENU_SELECTED_Y      30
#define MENU_SELECTED_HEIGHT 21U

static const uint8_t s_row_centers[3] = {16U, 40U, 64U};

static void AppView_Append(char *buffer, const char *text)
{
    while (*buffer != '\0')
    {
        buffer++;
    }
    while ((*buffer++ = *text++) != '\0')
    {
    }
}

static void AppView_FormatValue(int32_t value, char *buffer)
{
    char digits[12];
    uint8_t count = 0U;
    uint8_t position = 0U;
    uint32_t magnitude = (value < 0) ? (uint32_t)(-(int64_t)value) : (uint32_t)value;

    do
    {
        digits[count++] = (char)('0' + (magnitude % 10U));
        magnitude /= 10U;
    } while (magnitude != 0U);

    if (value < 0)
    {
        buffer[position++] = '-';
    }
    while (count > 0U)
    {
        buffer[position++] = digits[--count];
    }
    buffer[position] = '\0';
}

static void AppView_FormatCenti(int32_t centi, char *buffer)
{
    char digits[12];
    uint8_t count = 0U;
    uint8_t position = 0U;
    uint32_t magnitude = (centi < 0) ? (uint32_t)(-(int64_t)centi) : (uint32_t)centi;
    uint32_t whole = magnitude / 100U;
    uint8_t fraction = (uint8_t)(magnitude % 100U);

    do
    {
        digits[count++] = (char)('0' + (whole % 10U));
        whole /= 10U;
    } while (whole != 0U);

    if (centi < 0 && magnitude != 0U)
    {
        buffer[position++] = '-';
    }
    while (count > 0U)
    {
        buffer[position++] = digits[--count];
    }
    buffer[position++] = '.';
    buffer[position++] = (char)('0' + (fraction / 10U));
    buffer[position++] = (char)('0' + (fraction % 10U));
    buffer[position] = '\0';
}

static void AppView_FormatVoltage(uint16_t decivolts, char *buffer)
{
    char digits[6];
    uint8_t count = 0U;
    uint8_t position = 0U;
    uint16_t whole = decivolts / 10U;
    uint8_t fraction = (uint8_t)(decivolts % 10U);

    do
    {
        digits[count++] = (char)('0' + (whole % 10U));
        whole /= 10U;
    } while (whole != 0U);

    while (count > 0U)
    {
        buffer[position++] = digits[--count];
    }
    buffer[position++] = '.';
    buffer[position++] = (char)('0' + fraction);
    buffer[position++] = 'V';
    buffer[position] = '\0';
}

static app_param_index_t AppView_OffsetParam(app_param_index_t index, int8_t delta)
{
    int16_t next = (int16_t)index + delta;

    if (next < 0)
    {
        next = (int16_t)(APP_PARAM_COUNT - 1);
    }
    else if (next >= (int16_t)APP_PARAM_COUNT)
    {
        next = 0;
    }
    return (app_param_index_t)next;
}

static void AppView_FormatParamValue(app_param_index_t index,
                                   const app_params_t *params, char *buffer)
{
    int32_t raw = AppParams_GetValue(params, index);

    if (index == APP_PARAM_DOWN_SPEED_PPS || index == APP_PARAM_UP_SPEED_PPS)
    {
        AppView_FormatCenti(
            (int32_t)AppUnits_PpsToCentiMmPerSec((uint16_t)raw), buffer);
    }
    else if (index == APP_PARAM_BOTTOM_POS || index == APP_PARAM_TOP_POS)
    {
        AppView_FormatCenti(AppUnits_PulsesToCentiMm(raw), buffer);
    }
    else
    {
        AppView_FormatValue(raw, buffer);
    }
}

static void AppView_FormatParamText(app_param_index_t index,
                                    const app_params_t *params, char *buffer)
{
    char value[16];

    AppView_FormatParamValue(index, params, value);
    buffer[0] = '\0';
    AppView_Append(buffer, AppParams_Label(index));
    AppView_Append(buffer, " ");
    AppView_Append(buffer, value);
    if (UiText_Width(buffer) > MENU_PARAM_WIDTH)
    {
        buffer[0] = '\0';
        AppView_Append(buffer, AppParams_Label(index));
        AppView_Append(buffer, value);
    }
}

static void AppView_DrawManual(void)
{
    PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT,
                             UI_COLOR_BLACK);
    PlatformDisplay_FillRect(MANUAL_DIVIDER_1, 0, 1U, APP_VIEW_HEIGHT,
                             UI_COLOR_WHITE);
    PlatformDisplay_FillRect(MANUAL_DIVIDER_2, 0, 1U, APP_VIEW_HEIGHT,
                             UI_COLOR_WHITE);
    UiText_DrawCentered(26, 28, "UP", UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(80, 28, "TRIG", UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(133, 28, "DOWN", UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(26, 52, "上行", UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(80, 52, "归零", UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(133, 52, "下行", UI_COLOR_WHITE, UI_COLOR_BLACK);
}

static void AppView_DrawMenuRow(const app_view_state_t *state,
                                app_param_index_t index, uint8_t row)
{
    bool selected = (row == 1U);
    char text[32];

    if (selected)
    {
        PlatformDisplay_FillRect(MENU_PARAM_X, MENU_SELECTED_Y, MENU_PARAM_WIDTH,
                                 MENU_SELECTED_HEIGHT, UI_COLOR_WHITE);
    }

    AppView_FormatParamText(index, &state->params, text);
    UiText_DrawCentered(MENU_PARAM_CENTER_X, s_row_centers[row], text,
                        selected ? UI_COLOR_BLACK : UI_COLOR_WHITE,
                        selected ? UI_COLOR_WHITE : UI_COLOR_BLACK);
}

static void AppView_DrawMenu(const app_view_state_t *state)
{
    char voltage[10];
    app_param_index_t previous = AppView_OffsetParam(state->selected_param, -1);
    app_param_index_t next = AppView_OffsetParam(state->selected_param, 1);

    PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT,
                             UI_COLOR_BLACK);
    PlatformDisplay_FillRect(MENU_DIVIDER, 0, 1U, APP_VIEW_HEIGHT,
                             UI_COLOR_WHITE);

    UiText_DrawCentered(27, s_row_centers[0], "电压:",
                        UI_COLOR_WHITE, UI_COLOR_BLACK);
    AppView_FormatVoltage(state->battery_decivolts, voltage);
    UiText_DrawCentered(27, s_row_centers[1], voltage,
                        UI_COLOR_WHITE, UI_COLOR_BLACK);
    UiText_DrawCentered(27, s_row_centers[2],
                        state->battery_low ? "低压" : "正常",
                        state->battery_low ? UI_COLOR_RED : UI_COLOR_WHITE,
                        UI_COLOR_BLACK);

    AppView_DrawMenuRow(state, previous, 0U);
    AppView_DrawMenuRow(state, state->selected_param, 1U);
    AppView_DrawMenuRow(state, next, 2U);
}

static void AppView_DrawEdit(const app_view_state_t *state)
{
    char title[64] = "";
    char values[64] = "";
    char unit[32] = "";
    char old_value[12];
    char new_value[12];

    PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT,
                             UI_COLOR_WHITE);

    AppView_Append(title, "正在设置 ");
    AppView_Append(title, AppParams_Label(state->edit_param));

    AppView_FormatParamValue(state->edit_param, &state->edit_old, old_value);
    AppView_FormatParamValue(state->edit_param, &state->edit_new, new_value);
    AppView_Append(values, "旧: ");
    AppView_Append(values, old_value);
    AppView_Append(values, " 新: ");
    AppView_Append(values, new_value);

    AppView_Append(unit, "单位: ");
    AppView_Append(unit, AppParams_Unit(state->edit_param));

    UiText_DrawCentered(VIEW_CENTER_X, s_row_centers[0], title,
                        UI_COLOR_BLACK, UI_COLOR_WHITE);
    UiText_DrawCentered(VIEW_CENTER_X, s_row_centers[1], values,
                        UI_COLOR_BLACK, UI_COLOR_WHITE);
    UiText_DrawCentered(VIEW_CENTER_X, s_row_centers[2], unit,
                        UI_COLOR_BLACK, UI_COLOR_WHITE);
}

static void AppView_DrawNotice(ui_color_t background, const char *line1,
                               const char *line2)
{
    PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT, background);
    UiText_DrawCentered(VIEW_CENTER_X, 28, line1,
                        UI_COLOR_BLACK, background);
    UiText_DrawCentered(VIEW_CENTER_X, 52, line2,
                        UI_COLOR_BLACK, background);
}

void AppView_Render(const app_view_state_t *state)
{
    switch (state->screen)
    {
        case APP_VIEW_SCREEN_MANUAL:
            AppView_DrawManual();
            break;
        case APP_VIEW_SCREEN_HOMING:
            AppView_DrawNotice(UI_COLOR_GREEN, "正在进行 自动归零", "请勿触碰");
            break;
        case APP_VIEW_SCREEN_MENU:
            AppView_DrawMenu(state);
            break;
        case APP_VIEW_SCREEN_EDIT:
            AppView_DrawEdit(state);
            break;
        case APP_VIEW_SCREEN_WELD:
            AppView_DrawNotice(UI_COLOR_GREEN, "正在进行 焊接循环", "请勿触碰");
            break;
        case APP_VIEW_SCREEN_LOW_VOLTAGE:
            AppView_DrawNotice(UI_COLOR_RED, "电压过低 无法焊接", "按任意键 返回菜单");
            break;
        case APP_VIEW_SCREEN_ERROR:
            AppView_DrawNotice(UI_COLOR_RED, "其他报错 也可显示", "按任意键 返回菜单");
            break;
        default:
            PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT,
                                     UI_COLOR_BLACK);
            break;
    }

    PlatformDisplay_Present();
}
