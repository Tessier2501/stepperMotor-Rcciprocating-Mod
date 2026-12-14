#include "ui_input.h"

#include <stddef.h>

#define UI_INPUT_QUEUE_SIZE 16U

typedef struct
{
    bool raw;
    bool stable;
    bool long_fired;
    bool very_long_fired;
    bool suppress_short;
    bool cancel_until_release;
    uint32_t changed_ms;
    uint32_t press_ms;
    uint32_t repeat_ms;
} ui_button_t;

static ui_button_t s_buttons[UI_KEY_COUNT];
static ui_input_event_t s_events[UI_INPUT_QUEUE_SIZE];
static uint8_t s_event_head;
static uint8_t s_event_count;
static uint16_t s_repeat_period_ms = 100U;
static bool s_both_blocked;

static void UiInput_Push(ui_key_t key, ui_input_event_type_t type)
{
    uint8_t tail;

    if (s_event_count >= UI_INPUT_QUEUE_SIZE)
    {
        return;
    }
    tail = (uint8_t)((s_event_head + s_event_count) % UI_INPUT_QUEUE_SIZE);
    s_events[tail].key = key;
    s_events[tail].type = type;
    s_event_count++;
}

static void UiInput_InitButton(ui_button_t *button, bool raw, uint32_t now_ms)
{
    button->raw = raw;
    button->stable = raw;
    button->long_fired = false;
    button->very_long_fired = false;
    button->suppress_short = false;
    button->cancel_until_release = false;
    button->changed_ms = now_ms;
    button->press_ms = raw ? now_ms : 0U;
    button->repeat_ms = now_ms;
}

__attribute__((noinline, noclone))
static void UiInput_UpdateButton(ui_button_t *button, ui_key_t key,
                                 bool raw, uint32_t now_ms, bool blocked)
{
    bool stable_before = button->stable;

    if (raw != button->raw)
    {
        button->raw = raw;
        button->changed_ms = now_ms;
    }

    if (raw != button->stable &&
        (uint32_t)(now_ms - button->changed_ms) >= UI_INPUT_DEBOUNCE_MS)
    {
        button->stable = raw;
        if (raw)
        {
            button->press_ms = now_ms;
            button->repeat_ms = now_ms;
            button->long_fired = false;
            button->very_long_fired = false;
            button->suppress_short = false;
            if (button->cancel_until_release)
            {
                button->long_fired = true;
                button->very_long_fired = true;
                button->suppress_short = true;
            }
        }
    }

    if (button->stable && !blocked)
    {
        uint32_t held_ms = (uint32_t)(now_ms - button->press_ms);

        if (!button->long_fired && held_ms >= UI_INPUT_LONG_PRESS_MS)
        {
            button->long_fired = true;
            button->suppress_short = true;
            button->repeat_ms = now_ms;
            UiInput_Push(key, UI_INPUT_EVENT_LONG);
        }
        if (key == UI_KEY_OK && !button->very_long_fired &&
            held_ms >= UI_INPUT_VERY_LONG_PRESS_MS)
        {
            button->very_long_fired = true;
            button->suppress_short = true;
            UiInput_Push(key, UI_INPUT_EVENT_VERY_LONG);
        }
        if (button->long_fired && !button->very_long_fired &&
            key != UI_KEY_OK && s_repeat_period_ms > 0U &&
            (uint32_t)(now_ms - button->repeat_ms) >= s_repeat_period_ms)
        {
            button->repeat_ms = now_ms;
            UiInput_Push(key, UI_INPUT_EVENT_REPEAT);
        }
    }

    if (stable_before && !button->stable)
    {
        if (!button->suppress_short)
        {
            UiInput_Push(key, UI_INPUT_EVENT_SHORT);
        }
    }
    if (!button->raw && !button->stable)
    {
        button->cancel_until_release = false;
    }
}

void UiInput_Init(uint32_t now_ms, bool up, bool down, bool ok)
{
    s_event_head = 0U;
    s_event_count = 0U;
    UiInput_InitButton(&s_buttons[UI_KEY_UP], up, now_ms);
    UiInput_InitButton(&s_buttons[UI_KEY_DOWN], down, now_ms);
    UiInput_InitButton(&s_buttons[UI_KEY_OK], ok, now_ms);
    s_both_blocked = up && down;
}

void UiInput_SetRepeatMs(uint16_t repeat_ms)
{
    s_repeat_period_ms = repeat_ms;
}

void UiInput_Update(uint32_t now_ms, bool up, bool down, bool ok)
{
    bool blocked;

    if (up && down)
    {
        s_both_blocked = true;
    }
    blocked = s_both_blocked;
    UiInput_UpdateButton(&s_buttons[UI_KEY_UP], UI_KEY_UP, up, now_ms, blocked);
    UiInput_UpdateButton(&s_buttons[UI_KEY_DOWN], UI_KEY_DOWN, down, now_ms, blocked);
    if (blocked)
    {
        s_buttons[UI_KEY_UP].suppress_short = true;
        s_buttons[UI_KEY_DOWN].suppress_short = true;
        s_buttons[UI_KEY_UP].long_fired = true;
        s_buttons[UI_KEY_DOWN].long_fired = true;
    }
    if (!s_buttons[UI_KEY_UP].stable && !s_buttons[UI_KEY_DOWN].stable)
    {
        s_both_blocked = false;
    }
    UiInput_UpdateButton(&s_buttons[UI_KEY_OK], UI_KEY_OK, ok, now_ms, false);
}

bool UiInput_Poll(ui_input_event_t *event)
{
    if (event == NULL || s_event_count == 0U)
    {
        return false;
    }
    *event = s_events[s_event_head];
    s_event_head = (uint8_t)((s_event_head + 1U) % UI_INPUT_QUEUE_SIZE);
    s_event_count--;
    return true;
}

void UiInput_ClearEvents(void)
{
    s_event_head = 0U;
    s_event_count = 0U;
}

void UiInput_CancelHeld(void)
{
    for (uint8_t i = 0U; i < (uint8_t)UI_KEY_COUNT; i++)
    {
        if (s_buttons[i].raw || s_buttons[i].stable)
        {
            s_buttons[i].long_fired = true;
            s_buttons[i].very_long_fired = true;
            s_buttons[i].suppress_short = true;
            s_buttons[i].cancel_until_release = true;
        }
    }
    UiInput_ClearEvents();
}
