#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#ifndef APP_AXIS_COUNT
#error "APP_AXIS_COUNT must be defined by the build system"
#endif

#if APP_AXIS_COUNT < 1U || APP_AXIS_COUNT > 2U
#error "APP_AXIS_COUNT must be 1 or 2"
#endif

#define APP_AXIS_TRANSLATION 0U
#if APP_AXIS_COUNT > 1U
#define APP_AXIS_ROTATION 1U
#endif

#define APP_MOTION_MIN_SPEED_PPS 200U
#define APP_MOTION_MAX_SPEED_PPS 32000U

#endif