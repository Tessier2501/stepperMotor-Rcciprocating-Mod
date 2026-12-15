#ifndef UI_INPUT_H
#define UI_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#define UI_INPUT_DEBOUNCE_MS      20U
#define UI_INPUT_LONG_PRESS_MS    1000U
#define UI_INPUT_VERY_LONG_PRESS_MS 5000U

typedef enum
{
    UI_KEY_UP = 0,
    UI_KEY_DOWN,
    UI_KEY_OK,
    UI_KEY_COUNT
} ui_key_t;

typedef enum
{
    UI_INPUT_EVENT_SHORT = 0,
    UI_INPUT_EVENT_LONG,
    UI_INPUT_EVENT_VERY_LONG,
    UI_INPUT_EVENT_REPEAT
} ui_input_event_type_t;

typedef struct
{
    ui_key_t key;
    ui_input_event_type_t type;
} ui_input_event_t;

void UiInput_Init(uint32_t now_ms, bool up, bool down, bool ok);
void UiInput_SetRepeatMs(uint16_t repeat_ms);
void UiInput_Update(uint32_t now_ms, bool up, bool down, bool ok);
bool UiInput_Poll(ui_input_event_t *event);
void UiInput_ClearEvents(void);
void UiInput_CancelHeld(void);

#endif
