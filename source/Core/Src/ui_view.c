#include "ui_view.h"
#include "ui_draw.h"
#include "ui_param.h"
#include "ui_text.h"

#include <string.h>

typedef struct
{
    char *cursor;
    char *end;
} ui_writer_t;

typedef struct
{
    ui_page_t page;
    ui_fault_reason_t fault_reason;
    app_voltage_condition_t voltage_condition;
    uint16_t vbus_dv;
    uint8_t software_index;
    uint8_t hardware_index;
    bool has_draft;
    app_params_t params;
    app_params_t draft;
} ui_view_key_t;

static const app_params_t s_zero_params;
static ui_view_key_t s_last_key;
static bool s_last_valid;

static void UiView_WriterInit(ui_writer_t *writer, char *buffer, size_t size)
{
    writer->cursor = buffer;
    writer->end = buffer + size - 1U;
    if (size > 0U)
    {
        buffer[0] = '\0';
    }
}

static void UiView_WriteChar(ui_writer_t *writer, char value)
{
    if (writer->cursor < writer->end)
    {
        *writer->cursor++ = value;
        *writer->cursor = '\0';
    }
}

static void UiView_WriteText(ui_writer_t *writer, const char *text)
{
    while (*text != '\0')
    {
        UiView_WriteChar(writer, *text++);
    }
}

static void UiView_WriteUnsigned(ui_writer_t *writer, uint32_t value)
{
    char digits[10];
    uint8_t count = 0U;

    do
    {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);

    while (count > 0U)
    {
        UiView_WriteChar(writer, digits[--count]);
    }
}

static void UiView_WriteScaled(ui_writer_t *writer, int32_t scaled,
                               uint8_t decimals, const char *suffix)
{
    uint32_t value = (scaled < 0) ? 0U - (uint32_t)scaled : (uint32_t)scaled;
    uint32_t divisor = 1U;

    if (scaled < 0)
    {
        UiView_WriteChar(writer, '-');
    }
    for (uint8_t i = 0U; i < decimals; i++)
    {
        divisor *= 10U;
    }
    UiView_WriteUnsigned(writer, value / divisor);
    if (decimals > 0U)
    {
        uint32_t fraction = value % divisor;
        uint32_t place = divisor / 10U;

        UiView_WriteChar(writer, '.');
        while (place > 0U)
        {
            UiView_WriteChar(writer, (char)('0' + (fraction / place)));
            fraction %= place;
            place /= 10U;
        }
    }
    UiView_WriteText(writer, suffix);
}

static void UiView_FormatVoltage(char *buffer, size_t size, uint16_t vbus_mv)
{
    ui_writer_t writer;

    UiView_WriterInit(&writer, buffer, size);
    UiView_WriteText(&writer, "电压: ");
    UiView_WriteScaled(&writer, (int32_t)(vbus_mv / 100U), 1U, "V");
}

static void UiView_FormatSpeed(char *buffer, size_t size, uint16_t mm_per_s)
{
    ui_writer_t writer;

    UiView_WriterInit(&writer, buffer, size);
    UiView_WriteScaled(&writer, (int32_t)mm_per_s, 0U, " mm/s");
}

static void UiView_FormatPosition(char *buffer, size_t size, int32_t mm_x10)
{
    ui_writer_t writer;

    UiView_WriterInit(&writer, buffer, size);
    UiView_WriteScaled(&writer, mm_x10, 1U, " mm");
}

static void UiView_SoftwareContent(uint8_t index, const app_params_t *params,
                                   char *label, size_t label_size,
                                   char *value, size_t value_size)
{
    ui_writer_t writer;
    int32_t scaled = 0;
    uint8_t decimals = 0U;
    const char *suffix = "";

    UiView_WriterInit(&writer, label, label_size);
    switch ((ui_software_param_t)index)
    {
        case UI_SOFTWARE_TRIGGER_MODE:
            UiView_WriteText(&writer, "触发模式:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteText(&writer, params->trigger_mode ==
                                            APP_TRIGGER_MODE_TIMED
                                        ? "定时"
                                        : "压力");
            return;
        case UI_SOFTWARE_DOWN_SPEED:
            UiView_WriteText(&writer, "下行速度:");
            UiView_FormatSpeed(value, value_size, params->down_speed_mm_s);
            return;
        case UI_SOFTWARE_UP_SPEED:
            UiView_WriteText(&writer, "上行速度:");
            UiView_FormatSpeed(value, value_size, params->up_speed_mm_s);
            return;
        case UI_SOFTWARE_BOTTOM_POS:
            UiView_WriteText(&writer, "下止点:");
            UiView_FormatPosition(value, value_size,
                                  params->bottom_pos_mm_x10);
            return;
        case UI_SOFTWARE_TOP_POS:
            UiView_WriteText(&writer, "上止点:");
            UiView_FormatPosition(value, value_size,
                                  params->top_pos_mm_x10);
            return;
        case UI_SOFTWARE_PRESSURE_DELAY:
            UiView_WriteText(&writer, "压力等待:");
            scaled = (int32_t)params->delay_ms;
            suffix = " ms";
            break;
        case UI_SOFTWARE_PRE_TRIG_DELAY:
            UiView_WriteText(&writer, "触发前等待:");
            scaled = (int32_t)params->pre_trig_ms;
            suffix = " ms";
            break;
        case UI_SOFTWARE_TRIG_TIME:
            UiView_WriteText(&writer, "触发时长:");
            scaled = (int32_t)params->trig_ms;
            suffix = " ms";
            break;
        case UI_SOFTWARE_POST_TRIG_DELAY:
            UiView_WriteText(&writer, "触发后等待:");
            scaled = (int32_t)params->post_trig_ms;
            suffix = " ms";
            break;
#if APP_AXIS_COUNT > 1U
        case UI_SOFTWARE_ROT_ANGLE:
            UiView_WriteText(&writer, "旋转角度:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteScaled(&writer, (int32_t)params->rot_angle_deg,
                               0U, " deg");
            return;
        case UI_SOFTWARE_WELD_COUNT:
            UiView_WriteText(&writer, "焊接次数:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteUnsigned(&writer, params->weld_count);
            return;
#endif
        default:
            UiView_WriteText(&writer, "参数:");
            scaled = 0;
            suffix = "";
            break;
    }

    UiView_WriterInit(&writer, value, value_size);
    UiView_WriteScaled(&writer, scaled, decimals, suffix);
}

static void UiView_HardwareContent(uint8_t index, const app_params_t *params,
                                   char *label, size_t label_size,
                                   char *value, size_t value_size)
{
    ui_writer_t writer;

    UiView_WriterInit(&writer, label, label_size);
    switch ((ui_hardware_param_t)index)
    {
        case UI_HARDWARE_LEAD:
            UiView_WriteText(&writer, "丝杆导程:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteScaled(&writer,
                               (int32_t)(params->hardware.lead_mm_x100 / 100U),
                               0U, " mm");
            return;
        case UI_HARDWARE_TRAVEL:
            UiView_WriteText(&writer, "丝杆行程:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteScaled(&writer, (int32_t)params->hardware.travel_mm,
                               0U, " mm");
            return;
        case UI_HARDWARE_STEP_ANGLE:
            UiView_WriteText(&writer, "电机1步距角:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteScaled(&writer,
                               (int32_t)params->hardware.motor_1.step_angle_deg_x10,
                               1U, " deg");
            return;
        case UI_HARDWARE_MICROSTEP:
            UiView_WriteText(&writer, "电机1细分:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteUnsigned(&writer, params->hardware.motor_1.microstepping);
            return;
#if APP_AXIS_COUNT > 1U
        case UI_HARDWARE_MOTOR2_STEP_ANGLE:
            UiView_WriteText(&writer, "电机2步距角:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteScaled(&writer,
                               (int32_t)params->hardware.motor_2.step_angle_deg_x10,
                               1U, " deg");
            return;
        case UI_HARDWARE_MOTOR2_MICROSTEP:
            UiView_WriteText(&writer, "电机2细分:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteUnsigned(&writer, params->hardware.motor_2.microstepping);
            return;
#endif
        default:
            UiView_WriteText(&writer, "规格:");
            UiView_WriterInit(&writer, value, value_size);
            UiView_WriteUnsigned(&writer, 0U);
            return;
    }
}

static void UiView_DrawFieldRow(const char *label, const char *value,
                                int16_t center_y)
{
    UiText_Draw(32, (int16_t)(center_y + 9), label,
                UI_TEXT_REGULAR, APP_COLOR_WHITE, APP_COLOR_BLACK);
    UiText_DrawRight(288, (int16_t)(center_y + 9), value,
                     UI_TEXT_REGULAR, APP_COLOR_WHITE, APP_COLOR_BLACK);
}

static void UiView_DrawActionBar(const char *left, const char *right)
{
    UiDraw_ActionButton(16, 122, 160, 40, left, UI_ICON_UP_DOWN);
    UiDraw_ActionButton(188, 122, 116, 40, right, UI_ICON_OK);
}

static void UiView_DrawEdit(const char *label, const char *value,
                            const char *new_value, const char *left,
                            const char *right)
{
    UiDraw_Frame(16, 44, 288, 70);
    UiView_DrawFieldRow(label, value, 64);
    UiView_DrawFieldRow("新值:", new_value, 94);
    UiView_DrawActionBar(left, right);
}

static const app_params_t *UiView_BaseParams(const ui_view_model_t *model)
{
    return (model->params != NULL) ? model->params : &s_zero_params;
}

static const app_params_t *UiView_DraftParams(const ui_view_model_t *model)
{
    return (model->draft_params != NULL) ? model->draft_params
                                         : UiView_BaseParams(model);
}

static void UiView_DrawSoftwareField(const ui_view_model_t *model)
{
    char label[32];
    char value[32];

    UiView_SoftwareContent(model->software_index, UiView_BaseParams(model),
                           label, sizeof(label), value, sizeof(value));
    PlatformDisplay_FillRect(18, 80, 284, 28, APP_COLOR_BLACK);
    UiView_DrawFieldRow(label, value, 94);
}

static void UiView_DrawHardwareField(const ui_view_model_t *model)
{
    char label[32];
    char value[32];

    UiView_HardwareContent(model->hardware_index, UiView_DraftParams(model),
                           label, sizeof(label), value, sizeof(value));
    PlatformDisplay_FillRect(18, 80, 284, 28, APP_COLOR_BLACK);
    UiView_DrawFieldRow(label, value, 94);
}

static void UiView_DrawNewValueRow(const ui_view_model_t *model)
{
    char label[32];
    char value[32];
    const app_params_t *draft = UiView_DraftParams(model);

    if (model->page == UI_PAGE_SETTINGS)
    {
        UiView_SoftwareContent(model->software_index, draft, label,
                               sizeof(label), value, sizeof(value));
    }
    else
    {
        UiView_HardwareContent(model->hardware_index, draft, label,
                               sizeof(label), value, sizeof(value));
    }
    PlatformDisplay_FillRect(18, 80, 284, 28, APP_COLOR_BLACK);
    UiView_DrawFieldRow("新值:", value, 94);
}

static void UiView_DrawWarning(const char *text)
{
    UiText_DrawCentered(APP_DISPLAY_WIDTH / 2, 52, text, UI_TEXT_REGULAR,
                        APP_COLOR_WHITE, APP_COLOR_BLACK);
}

static void UiView_HeaderVoltage(const ui_view_model_t *model,
                                 char *buffer, size_t size)
{
    UiView_FormatVoltage(buffer, size, model->vbus_mv);
}

static void UiView_DrawPageHeader(const ui_view_model_t *model)
{
    char value[24];
    const char *title;
    app_color_t background;

    if (model->page == UI_PAGE_MANUAL)
    {
        UiDraw_Header("手动", "未归零", APP_COLOR_YELLOW);
        return;
    }

    switch (model->page)
    {
        case UI_PAGE_READY:
            title = "待机";
            background = APP_COLOR_GREEN;
            break;
        case UI_PAGE_SETTINGS:
            title = "参数设置";
            background = APP_COLOR_GREEN;
            break;
        case UI_PAGE_HARDWARE_STANDBY:
            title = "硬件";
            background = APP_COLOR_CYAN;
            break;
        case UI_PAGE_HARDWARE_SETTINGS:
            title = "硬件设置";
            background = APP_COLOR_CYAN;
            break;
        case UI_PAGE_WELDING:
            title = "焊接中";
            background = APP_COLOR_YELLOW;
            break;
        case UI_PAGE_HOMING:
            title = "归零中";
            background = APP_COLOR_YELLOW;
            break;
        case UI_PAGE_VOLTAGE_FAULT:
            title = "电压异常";
            background = APP_COLOR_DARK_RED;
            break;
        case UI_PAGE_MOTION_FAULT:
            title = "运动异常";
            background = APP_COLOR_DARK_RED;
            break;
        default:
            title = "手动";
            background = APP_COLOR_YELLOW;
            break;
    }
    UiView_HeaderVoltage(model, value, sizeof(value));
    UiDraw_Header(title, value, background);
}

void UiView_Render(const ui_view_model_t *model)
{
    const app_params_t *params;
    const app_params_t *draft;
    char label[32];
    char value[32];
    char new_value[32];
    const char *left = "参数调整";
    const char *right = "保存";

    if (model == NULL)
    {
        return;
    }
    params = UiView_BaseParams(model);
    draft = UiView_DraftParams(model);
    PlatformDisplay_FillRect(0, 0, APP_DISPLAY_WIDTH, APP_DISPLAY_HEIGHT,
                             APP_COLOR_BLACK);
    UiView_DrawPageHeader(model);

    switch (model->page)
    {
        case UI_PAGE_MANUAL:
            UiText_DrawCentered(160, 62, "按确认键", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 92, "启动归零", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            UiView_DrawActionBar("焊头动作", "归零");
            break;

        case UI_PAGE_READY:
            UiText_DrawCentered(160, 52, "脚踏可用", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            UiDraw_Frame(16, 74, 288, 40);
            UiView_DrawSoftwareField(model);
            UiView_DrawActionBar("参数选择", "设置");
            break;

        case UI_PAGE_SETTINGS:
            UiView_SoftwareContent(model->software_index, params, label,
                                   sizeof(label), value, sizeof(value));
            UiView_SoftwareContent(model->software_index, draft, label,
                                   sizeof(label), new_value,
                                   sizeof(new_value));
            UiView_DrawEdit(label, value, new_value, left, right);
            break;

        case UI_PAGE_HARDWARE_STANDBY:
            UiView_DrawWarning("修改规格将初始化所有参数");
            UiDraw_Frame(16, 74, 288, 40);
            UiView_DrawHardwareField(model);
            UiView_DrawActionBar("规格选择", "设置");
            break;

        case UI_PAGE_HARDWARE_SETTINGS:
            UiView_HardwareContent(model->hardware_index, params, label,
                                   sizeof(label), value, sizeof(value));
            UiView_HardwareContent(model->hardware_index, draft, label,
                                   sizeof(label), new_value,
                                   sizeof(new_value));
            UiView_DrawEdit(label, value, new_value, "规格调整", right);
            break;

        case UI_PAGE_WELDING:
            UiText_DrawCentered(160, 61, "正在进行", UI_TEXT_PROMINENT,
                                APP_COLOR_YELLOW, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 99, "焊接循环", UI_TEXT_PROMINENT,
                                APP_COLOR_YELLOW, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 132, "请勿靠近焊头", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            break;

        case UI_PAGE_HOMING:
            UiText_DrawCentered(160, 61, "正在进行", UI_TEXT_PROMINENT,
                                APP_COLOR_YELLOW, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 99, "自动归零", UI_TEXT_PROMINENT,
                                APP_COLOR_YELLOW, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 132, "请勿靠近焊头", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            break;

        case UI_PAGE_VOLTAGE_FAULT:
            UiText_DrawCentered(160, 61,
                                model->voltage_condition == APP_VOLTAGE_UNDER
                                    ? "欠压"
                                    : "超压",
                                UI_TEXT_PROMINENT, APP_COLOR_YELLOW,
                                APP_COLOR_BLACK);
            UiText_DrawCentered(160, 100, "焊头运动锁死", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 132, "等待电压恢复", UI_TEXT_REGULAR,
                                APP_COLOR_WHITE, APP_COLOR_BLACK);
            break;

        case UI_PAGE_MOTION_FAULT:
            UiText_DrawCentered(
                160, 61,
                model->fault_reason == UI_FAULT_HOMING ? "归零失败" : "运动失败",
                UI_TEXT_PROMINENT, APP_COLOR_YELLOW, APP_COLOR_BLACK);
            UiText_DrawCentered(160, 104, "按任意键返回手动",
                                UI_TEXT_REGULAR, APP_COLOR_WHITE,
                                APP_COLOR_BLACK);
            break;

        default:
            break;
    }
    PlatformDisplay_Present();
}

static void UiView_MakeKey(const ui_view_model_t *model, ui_view_key_t *key)
{
    memset(key, 0, sizeof(*key));
    key->page = model->page;
    key->fault_reason = model->fault_reason;
    if (model->page != UI_PAGE_MANUAL &&
        model->page != UI_PAGE_HOMING &&
        model->page != UI_PAGE_WELDING)
    {
        key->voltage_condition = model->voltage_condition;
        key->vbus_dv = (uint16_t)(model->vbus_mv / 100U);
    }
    key->software_index = model->software_index;
    key->hardware_index = model->hardware_index;
    if (model->params != NULL)
    {
        key->params = *model->params;
    }
    key->has_draft = model->draft_params != NULL;
    if (key->has_draft)
    {
        key->draft = *model->draft_params;
    }
}

bool UiView_Update(const ui_view_model_t *model)
{
    ui_view_key_t key;
    bool same_context;
    bool same_draft;
    bool redrawn = false;

    if (model == NULL)
    {
        return false;
    }
    UiView_MakeKey(model, &key);
    if (s_last_valid && memcmp(&key, &s_last_key, sizeof(key)) == 0)
    {
        return false;
    }

    same_context = s_last_valid &&
                   key.page == s_last_key.page &&
                   key.fault_reason == s_last_key.fault_reason &&
                   key.voltage_condition == s_last_key.voltage_condition &&
                   memcmp(&key.params, &s_last_key.params,
                          sizeof(key.params)) == 0;
    same_draft = s_last_valid &&
                 key.has_draft == s_last_key.has_draft &&
                 (!key.has_draft ||
                  memcmp(&key.draft, &s_last_key.draft,
                         sizeof(key.draft)) == 0);
    if (same_context)
    {
        if ((key.page == UI_PAGE_SETTINGS ||
             key.page == UI_PAGE_HARDWARE_SETTINGS) &&
            key.software_index == s_last_key.software_index &&
            key.hardware_index == s_last_key.hardware_index &&
            !same_draft)
        {
            UiView_DrawNewValueRow(model);
            redrawn = true;
        }
        else if (key.page == UI_PAGE_READY &&
                 key.software_index != s_last_key.software_index)
        {
            UiView_DrawSoftwareField(model);
            redrawn = true;
        }
        else if (key.page == UI_PAGE_HARDWARE_STANDBY &&
                 (key.hardware_index != s_last_key.hardware_index ||
                  !same_draft))
        {
            UiView_DrawHardwareField(model);
            redrawn = true;
        }
        if (key.vbus_dv != s_last_key.vbus_dv)
        {
            UiView_DrawPageHeader(model);
            redrawn = true;
        }
        if (redrawn)
        {
            PlatformDisplay_Present();
            s_last_key = key;
            s_last_valid = true;
            return true;
        }
    }

    UiView_Render(model);
    s_last_key = key;
    s_last_valid = true;
    return true;
}

void UiView_Invalidate(void)
{
    s_last_valid = false;
}
