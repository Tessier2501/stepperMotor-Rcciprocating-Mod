#include "app_motion.h"
#include "app_params.h"
#include "app_platform.h"

#define MOTION_START_PERIOD_TICKS \
    ((APP_MOTION_TIMER_CLOCK_HZ + (APP_MOTION_START_SPEED_PPS / 2U)) / \
     APP_MOTION_START_SPEED_PPS)
#define MOTION_RAMP_POINTS 150U

static volatile bool s_moving;
static volatile bool s_jogging;
static volatile bool s_done;
static volatile int32_t s_position;
static volatile uint32_t s_pulse_count;
static volatile uint32_t s_remaining_steps;
static volatile uint32_t s_ramp_steps;
static volatile uint32_t s_period_cruise;
static volatile app_motion_dir_t s_direction;
static volatile bool s_bounds_enabled;
static volatile int32_t s_min_position;
static volatile int32_t s_max_position;

static uint32_t AppMotion_PeriodFromPps(uint16_t speed_pps)
{
    uint32_t period;

    if (speed_pps < APP_PARAMS_MIN_SPEED_PPS ||
        speed_pps > APP_PARAMS_MAX_SPEED_PPS)
    {
        return 0U;
    }

    period = (APP_MOTION_TIMER_CLOCK_HZ + (speed_pps / 2U)) / speed_pps;
    if (period <= APP_MOTION_PULSE_WIDTH_TICKS ||
        period > APP_MOTION_MAX_PERIOD_TICKS)
    {
        return 0U;
    }
    return period;
}

static uint32_t AppMotion_RampPeriod(uint32_t point)
{
    int64_t start = (int64_t)MOTION_START_PERIOD_TICKS;
    int64_t target = (int64_t)s_period_cruise;
    int64_t delta;

    if (point >= MOTION_RAMP_POINTS)
    {
        point = MOTION_RAMP_POINTS - 1U;
    }

    delta = target - start;
    return (uint32_t)(start + ((delta * (int64_t)point) /
                              (int64_t)(MOTION_RAMP_POINTS - 1U)));
}

static void AppMotion_UpdatePeriod(void)
{
    uint32_t point;

    if (s_jogging || s_ramp_steps < 2U)
    {
        PlatformMotion_SetPeriod(s_period_cruise);
        return;
    }

    if (s_pulse_count < s_ramp_steps)
    {
        point = ((s_pulse_count - 1U) * (MOTION_RAMP_POINTS - 1U)) /
                (s_ramp_steps - 1U);
    }
    else if (s_remaining_steps < s_ramp_steps)
    {
        uint32_t remaining = (s_remaining_steps > 0U) ? (s_remaining_steps - 1U) : 0U;
        point = (remaining * (MOTION_RAMP_POINTS - 1U)) /
                (s_ramp_steps - 1U);
    }
    else
    {
        point = MOTION_RAMP_POINTS - 1U;
    }

    PlatformMotion_SetPeriod(AppMotion_RampPeriod(point));
}

static void AppMotion_Finish(void)
{
    s_moving = false;
    s_jogging = false;
    PlatformMotion_Stop();
    s_done = true;
}

static bool AppMotion_Start(app_motion_dir_t direction,
                            uint32_t steps,
                            uint16_t speed_pps,
                            bool jogging,
                            bool use_ramp)
{
    uint32_t initial_period;

    AppMotion_Stop();

    s_period_cruise = AppMotion_PeriodFromPps(speed_pps);
    if (s_period_cruise == 0U)
    {
        return false;
    }

    s_direction = direction;
    s_jogging = jogging;
    s_remaining_steps = steps;
    s_pulse_count = 0U;
    s_done = false;

    if (jogging || steps == 0U || !use_ramp ||
        s_period_cruise >= MOTION_START_PERIOD_TICKS)
    {
        s_ramp_steps = 0U;
    }
    else
    {
        s_ramp_steps = steps / 2U;
        if (s_ramp_steps > MOTION_RAMP_POINTS)
        {
            s_ramp_steps = MOTION_RAMP_POINTS;
        }
        if (s_ramp_steps < 2U)
        {
            s_ramp_steps = 0U;
        }
    }

    if (!jogging && steps == 0U)
    {
        s_jogging = false;
        s_done = true;
        return true;
    }

    if (s_bounds_enabled && steps > 0U &&
        ((direction == APP_MOTION_DIR_UP && s_position >= s_max_position) ||
         (direction == APP_MOTION_DIR_DOWN && s_position <= s_min_position)))
    {
        s_jogging = false;
        s_done = true;
        return true;
    }

    initial_period = (s_ramp_steps > 0U)
                         ? MOTION_START_PERIOD_TICKS
                         : s_period_cruise;
    s_moving = true;

    if (!PlatformMotion_Start(direction, initial_period))
    {
        s_moving = false;
        s_jogging = false;
        PlatformMotion_Stop();
        return false;
    }

    return true;
}

static bool AppMotion_StartFixedMoveTo(int32_t target_pos, uint16_t speed_pps)
{
    int64_t delta;
    app_motion_dir_t direction;

    if (s_moving)
    {
        AppMotion_Stop();
    }

    delta = (int64_t)target_pos - (int64_t)s_position;
    if (delta == 0)
    {
        s_done = true;
        return true;
    }
    if (delta > 0)
    {
        direction = APP_MOTION_DIR_UP;
    }
    else
    {
        direction = APP_MOTION_DIR_DOWN;
        delta = -delta;
    }
    if (delta > UINT32_MAX)
    {
        return false;
    }
    return AppMotion_Start(direction, (uint32_t)delta, speed_pps, false, false);
}

void AppMotion_Init(void)
{
    s_moving = false;
    s_jogging = false;
    s_done = false;
    s_position = 0;
    s_pulse_count = 0U;
    s_remaining_steps = 0U;
    s_ramp_steps = 0U;
    s_period_cruise = MOTION_START_PERIOD_TICKS;
    s_direction = APP_MOTION_DIR_DOWN;
    s_bounds_enabled = false;
    s_min_position = 0;
    s_max_position = 0;
    PlatformMotion_Stop();
}

bool AppMotion_StartJog(app_motion_dir_t direction, uint16_t speed_pps)
{
    return AppMotion_Start(direction, 0U, speed_pps, true, false);
}

bool AppMotion_StartMoveTo(int32_t target_pos, uint16_t speed_pps)
{
    int64_t delta;
    app_motion_dir_t direction;

    if (s_moving)
    {
        AppMotion_Stop();
    }

    delta = (int64_t)target_pos - (int64_t)s_position;
    if (delta == 0)
    {
        AppMotion_Stop();
        s_done = true;
        return true;
    }
    if (delta > 0)
    {
        direction = APP_MOTION_DIR_UP;
    }
    else
    {
        direction = APP_MOTION_DIR_DOWN;
        delta = -delta;
    }
    if (delta > UINT32_MAX)
    {
        return false;
    }
    return AppMotion_Start(direction, (uint32_t)delta, speed_pps, false, true);
}

bool AppMotion_StartRelative(app_motion_dir_t direction, uint32_t steps, uint16_t speed_pps)
{
    return AppMotion_Start(direction, steps, speed_pps, false, true);
}

bool AppMotion_SetTarget(int32_t target_pos, uint16_t speed_pps)
{
    int64_t delta;
    app_motion_dir_t direction;
    uint32_t period_cruise;
    uint32_t irq_state;
    bool moving;
    bool jogging;

    period_cruise = AppMotion_PeriodFromPps(speed_pps);
    if (period_cruise == 0U)
    {
        return false;
    }

    irq_state = PlatformIrqSave();
    moving = s_moving;
    jogging = s_jogging;

    if (!moving || jogging)
    {
        PlatformIrqRestore(irq_state);
        if (jogging)
        {
            AppMotion_Stop();
        }
        return AppMotion_StartFixedMoveTo(target_pos, speed_pps);
    }

    delta = (int64_t)target_pos - (int64_t)s_position;
    if (delta == 0)
    {
        PlatformIrqRestore(irq_state);
        AppMotion_Stop();
        s_done = true;
        return true;
    }

    direction = (delta > 0) ? APP_MOTION_DIR_UP : APP_MOTION_DIR_DOWN;
    if (direction != s_direction)
    {
        PlatformIrqRestore(irq_state);
        AppMotion_Stop();
        return AppMotion_StartFixedMoveTo(target_pos, speed_pps);
    }

    if (delta < 0)
    {
        delta = -delta;
    }
    if (delta > UINT32_MAX)
    {
        PlatformIrqRestore(irq_state);
        return false;
    }

    s_remaining_steps = (uint32_t)delta;
    s_ramp_steps = 0U;
    s_period_cruise = period_cruise;
    s_done = false;
    PlatformMotion_SetPeriod(s_period_cruise);
    PlatformIrqRestore(irq_state);
    return true;
}

void AppMotion_Stop(void)
{
    uint32_t irq_state = PlatformIrqSave();

    s_moving = false;
    s_jogging = false;
    s_done = false;
    s_ramp_steps = 0U;
    PlatformMotion_Stop();
    PlatformIrqRestore(irq_state);
}

bool AppMotion_IsMoving(void)
{
    return s_moving;
}

bool AppMotion_IsJogging(void)
{
    return s_moving && s_jogging;
}

bool AppMotion_TakeDone(void)
{
    bool done = s_done;
    s_done = false;
    return done;
}

int32_t AppMotion_GetPosition(void)
{
    return s_position;
}

void AppMotion_SetPosition(int32_t position)
{
    uint32_t irq_state = PlatformIrqSave();
    s_position = position;
    PlatformIrqRestore(irq_state);
}

bool AppMotion_SetBounds(bool enabled, int32_t min_position, int32_t max_position)
{
    uint32_t irq_state;

    if (enabled && min_position >= max_position)
    {
        return false;
    }
    irq_state = PlatformIrqSave();
    s_min_position = min_position;
    s_max_position = max_position;
    s_bounds_enabled = enabled;
    PlatformIrqRestore(irq_state);
    return true;
}

uint32_t AppMotion_GetPulseCount(void)
{
    return s_pulse_count;
}

app_motion_dir_t AppMotion_GetDirection(void)
{
    return s_direction;
}

void AppMotion_OnPulse(void)
{
    if (!s_moving)
    {
        return;
    }

    s_pulse_count++;
    s_position += (s_direction == APP_MOTION_DIR_UP) ? 1 : -1;

    if (s_bounds_enabled &&
        ((s_direction == APP_MOTION_DIR_UP && s_position >= s_max_position) ||
         (s_direction == APP_MOTION_DIR_DOWN && s_position <= s_min_position)))
    {
        AppMotion_Finish();
        return;
    }

    if (!s_jogging)
    {
        if (s_remaining_steps > 0U)
        {
            s_remaining_steps--;
        }
        if (s_remaining_steps == 0U)
        {
            AppMotion_Finish();
            return;
        }
    }

    AppMotion_UpdatePeriod();
}
