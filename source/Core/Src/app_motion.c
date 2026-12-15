#include "app_motion.h"
#include "app_platform.h"

#define MOTION_RAMP_POINTS 150U

typedef struct
{
    uint8_t axis;
    volatile bool moving;
    volatile bool jogging;
    volatile bool done;
    volatile int32_t position;
    volatile uint32_t pulse_count;
    volatile uint32_t remaining_steps;
    volatile uint32_t ramp_steps;
    volatile uint32_t period_cruise;
    volatile uint32_t start_period;
    volatile app_motion_dir_t direction;
    volatile bool bounds_enabled;
    volatile int32_t min_position;
    volatile int32_t max_position;
} app_motion_axis_t;

static app_motion_axis_t s_axes[APP_AXIS_COUNT];

static uint32_t AppMotion_PeriodFromPps(uint16_t speed_pps)
{
    uint32_t period;

    if (speed_pps < APP_MOTION_MIN_SPEED_PPS ||
        speed_pps > APP_MOTION_MAX_SPEED_PPS)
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

static uint32_t AppMotion_RampPeriod(const app_motion_axis_t *axis,
                                    uint32_t point)
{
    int32_t start = (int32_t)axis->start_period;
    int32_t target = (int32_t)axis->period_cruise;
    int32_t delta = target - start;

    return (uint32_t)(start + ((delta * (int32_t)point) /
                              (int32_t)(MOTION_RAMP_POINTS - 1U)));
}

static void AppMotion_UpdatePeriod(app_motion_axis_t *axis)
{
    uint32_t point;

    if (axis->pulse_count < axis->ramp_steps)
    {
        point = ((axis->pulse_count - 1U) * (MOTION_RAMP_POINTS - 1U)) /
                (axis->ramp_steps - 1U);
    }
    else if (axis->remaining_steps < axis->ramp_steps)
    {
        point = ((axis->remaining_steps - 1U) * (MOTION_RAMP_POINTS - 1U)) /
                (axis->ramp_steps - 1U);
    }
    else
    {
        point = MOTION_RAMP_POINTS - 1U;
    }

    PlatformMotion_SetPeriod(axis->axis,
                             AppMotion_RampPeriod(axis, point));
}

static void AppMotion_Finish(app_motion_axis_t *axis)
{
    axis->moving = false;
    axis->jogging = false;
    PlatformMotion_Stop(axis->axis);
    axis->done = true;
}

__attribute__((noinline, noclone))
static bool AppMotion_Start(uint8_t axis_index,
                            app_motion_dir_t direction,
                            uint32_t steps,
                            uint16_t speed_pps,
                            uint16_t ramp_start_pps,
                            bool jogging,
                            bool use_ramp)
{
    app_motion_axis_t *axis = &s_axes[axis_index];
    uint32_t initial_period;

    if (axis->moving)
    {
        AppMotion_Stop(axis_index);
    }
    axis->jogging = false;
    axis->done = false;
    axis->ramp_steps = 0U;
    axis->start_period = 0U;

    axis->period_cruise = AppMotion_PeriodFromPps(speed_pps);
    if (axis->period_cruise == 0U)
    {
        return false;
    }
    if (use_ramp)
    {
        axis->start_period = AppMotion_PeriodFromPps(ramp_start_pps);
        if (axis->start_period == 0U)
        {
            return false;
        }
    }

    axis->direction = direction;
    axis->jogging = jogging;
    axis->remaining_steps = steps;
    axis->pulse_count = 0U;

    if (jogging || steps == 0U || !use_ramp ||
        axis->period_cruise >= axis->start_period)
    {
        axis->ramp_steps = 0U;
    }
    else
    {
        axis->ramp_steps = steps / 2U;
        if (axis->ramp_steps > MOTION_RAMP_POINTS)
        {
            axis->ramp_steps = MOTION_RAMP_POINTS;
        }
        if (axis->ramp_steps < 2U)
        {
            axis->ramp_steps = 0U;
        }
    }

    if (!jogging && steps == 0U)
    {
        axis->done = true;
        return true;
    }

    if (axis->bounds_enabled && steps > 0U &&
        ((direction == APP_MOTION_DIR_POSITIVE &&
          axis->position >= axis->max_position) ||
         (direction == APP_MOTION_DIR_NEGATIVE &&
          axis->position <= axis->min_position)))
    {
        axis->jogging = false;
        axis->done = true;
        return true;
    }

    initial_period = (axis->ramp_steps > 0U)
                         ? axis->start_period
                         : axis->period_cruise;
    axis->moving = true;

    if (!PlatformMotion_Start(axis->axis, direction, initial_period))
    {
        axis->moving = false;
        axis->jogging = false;
        PlatformMotion_Stop(axis->axis);
        return false;
    }

    return true;
}

void AppMotion_Init(void)
{
    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        app_motion_axis_t *axis = &s_axes[i];

        axis->axis = i;
        axis->moving = false;
        axis->jogging = false;
        axis->done = false;
        axis->position = 0;
        axis->pulse_count = 0U;
        axis->remaining_steps = 0U;
        axis->ramp_steps = 0U;
        axis->period_cruise = 0U;
        axis->start_period = 0U;
        axis->direction = APP_MOTION_DIR_NEGATIVE;
        axis->bounds_enabled = false;
        axis->min_position = 0;
        axis->max_position = 0;
        PlatformMotion_Stop(i);
    }
}

bool AppMotion_StartJog(uint8_t axis, app_motion_dir_t direction,
                        uint16_t speed_pps)
{
    return AppMotion_Start(axis, direction, 0U, speed_pps, speed_pps,
                           true, false);
}

bool AppMotion_StartMoveTo(uint8_t axis_index, int32_t target_pos,
                           uint16_t speed_pps, uint16_t ramp_start_pps)
{
    app_motion_axis_t *axis = &s_axes[axis_index];
    int64_t delta;
    app_motion_dir_t direction;

    if (axis->moving)
    {
        AppMotion_Stop(axis_index);
    }

    delta = (int64_t)target_pos - (int64_t)axis->position;
    if (delta == 0)
    {
        axis->done = true;
        return true;
    }
    if (delta > 0)
    {
        direction = APP_MOTION_DIR_POSITIVE;
    }
    else
    {
        direction = APP_MOTION_DIR_NEGATIVE;
        delta = -delta;
    }
    return AppMotion_Start(axis_index, direction, (uint32_t)delta,
                           speed_pps, ramp_start_pps, false, true);
}

bool AppMotion_StartRelative(uint8_t axis, app_motion_dir_t direction,
                             uint32_t steps, uint16_t speed_pps,
                             uint16_t ramp_start_pps)
{
    return AppMotion_Start(axis, direction, steps, speed_pps, ramp_start_pps,
                           false, true);
}

static void AppMotion_StopAxis(app_motion_axis_t *axis)
{
    axis->moving = false;
    axis->jogging = false;
    axis->done = false;
    axis->ramp_steps = 0U;
    PlatformMotion_Stop(axis->axis);
}

__attribute__((noinline, noclone))
void AppMotion_Stop(uint8_t axis)
{
    uint32_t irq_state = PlatformIrqSave();

    AppMotion_StopAxis(&s_axes[axis]);
    PlatformIrqRestore(irq_state);
}

void AppMotion_StopAll(void)
{
    uint32_t irq_state = PlatformIrqSave();

    for (uint8_t i = 0U; i < (uint8_t)APP_AXIS_COUNT; i++)
    {
        AppMotion_StopAxis(&s_axes[i]);
    }
    PlatformIrqRestore(irq_state);
}

bool AppMotion_IsMoving(uint8_t axis)
{
    return s_axes[axis].moving;
}

bool AppMotion_IsJogging(uint8_t axis)
{
    return s_axes[axis].moving && s_axes[axis].jogging;
}

bool AppMotion_TakeDone(uint8_t axis)
{
    bool done = s_axes[axis].done;

    s_axes[axis].done = false;
    return done;
}

int32_t AppMotion_GetPosition(uint8_t axis)
{
    return s_axes[axis].position;
}

void AppMotion_SetPosition(uint8_t axis_index, int32_t position)
{
    uint32_t irq_state = PlatformIrqSave();

    s_axes[axis_index].position = position;
    PlatformIrqRestore(irq_state);
}

bool AppMotion_SetBounds(uint8_t axis_index, bool enabled,
                         int32_t min_position, int32_t max_position)
{
    uint32_t irq_state;

    if (enabled && min_position >= max_position)
    {
        return false;
    }
    irq_state = PlatformIrqSave();
    s_axes[axis_index].min_position = min_position;
    s_axes[axis_index].max_position = max_position;
    s_axes[axis_index].bounds_enabled = enabled;
    PlatformIrqRestore(irq_state);
    return true;
}

uint32_t AppMotion_GetPulseCount(uint8_t axis)
{
    return s_axes[axis].pulse_count;
}

void AppMotion_OnPulse(uint8_t axis_index)
{
    app_motion_axis_t *axis = &s_axes[axis_index];

    if (!axis->moving)
    {
        return;
    }

    axis->pulse_count++;
    axis->position += (axis->direction == APP_MOTION_DIR_POSITIVE) ? 1 : -1;

    if (axis->bounds_enabled &&
        ((axis->direction == APP_MOTION_DIR_POSITIVE &&
          axis->position >= axis->max_position) ||
         (axis->direction == APP_MOTION_DIR_NEGATIVE &&
          axis->position <= axis->min_position)))
    {
        AppMotion_Finish(axis);
        return;
    }

    if (!axis->jogging)
    {
        if (axis->remaining_steps > 0U)
        {
            axis->remaining_steps--;
        }
        if (axis->remaining_steps == 0U)
        {
            AppMotion_Finish(axis);
            return;
        }
    }

    if (axis->ramp_steps >= 2U)
    {
        AppMotion_UpdatePeriod(axis);
    }
}