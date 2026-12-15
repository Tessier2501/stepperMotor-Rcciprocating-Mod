#include "app.h"
#include "app_core.h"
#include "app_motion.h"
#include "app_platform.h"
#include "bsp_st7789.h"
#include "main.h"
#include "tim.h"
#include "ui_runtime.h"

#include <string.h>

#define PARAMS_FLASH_PAGE_ADDR     0x0800FC00UL
#define PARAMS_FLASH_ADDR          (PARAMS_FLASH_PAGE_ADDR + 0x100UL)
#define VBUS_ADC_CHANNEL        8U
#define VBUS_ADC_SAMPLES        4U
#define VBUS_ADC_REF_MV         3300U
#define VBUS_DIVIDER            11U
#define VBUS_ADC_MAX            4095U

_Static_assert(((uint64_t)VBUS_ADC_MAX * VBUS_ADC_REF_MV * VBUS_DIVIDER) <=
               UINT32_MAX, "bus voltage conversion overflow");

static uint16_t s_vbus_mv;
static uint32_t s_vbus_sample_ms;
static bool s_vbus_valid;

static void AppStm32_AdcInit(void)
{
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_ADCPRE) | RCC_CFGR_ADCPRE_DIV6;
    __HAL_RCC_ADC1_CLK_ENABLE();

    ADC1->CR1 = 0U;
    ADC1->CR2 = ADC_CR2_ADON;
    HAL_Delay(1U);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    while ((ADC1->CR2 & ADC_CR2_RSTCAL) != 0U)
    {
    }
    ADC1->CR2 |= ADC_CR2_CAL;
    while ((ADC1->CR2 & ADC_CR2_CAL) != 0U)
    {
    }

    ADC1->SQR1 = 0U;
    ADC1->SQR2 = 0U;
    ADC1->SQR3 = VBUS_ADC_CHANNEL;
    ADC1->SMPR2 = ADC_SMPR2_SMP8_0 | ADC_SMPR2_SMP8_1 | ADC_SMPR2_SMP8_2;
    ADC1->CR2 |= ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG;
}

static uint16_t AppStm32_ReadAdcRaw(void)
{
    ADC1->CR2 |= ADC_CR2_SWSTART;
    while ((ADC1->SR & ADC_SR_EOC) == 0U)
    {
    }
    return (uint16_t)ADC1->DR;
}

static uint16_t AppStm32_ReadVbusMv(uint32_t now)
{
    uint32_t sum = 0U;
    uint32_t raw;

    if (!s_vbus_valid ||
        (uint32_t)(now - s_vbus_sample_ms) >= APP_VBUS_SAMPLE_PERIOD_MS)
    {
        for (uint32_t i = 0U; i < VBUS_ADC_SAMPLES; i++)
        {
            sum += AppStm32_ReadAdcRaw();
        }
        raw = sum / VBUS_ADC_SAMPLES;
        s_vbus_mv = (uint16_t)((raw * VBUS_ADC_REF_MV * VBUS_DIVIDER) /
                               VBUS_ADC_MAX);
        s_vbus_sample_ms = now;
        s_vbus_valid = true;
    }
    return s_vbus_mv;
}

static app_input_t AppStm32_ReadInputs(uint32_t now)
{
    app_input_t input;
    uint32_t input_bits = GPIOB->IDR;

    input.up_pressed = (input_bits & Up_Pin) == 0U;
    input.down_pressed = (input_bits & Down_Pin) == 0U;
    input.ok_pressed = (input_bits & Ok_Pin) == 0U;
    input.limit_active = (input_bits & Limit_Pin) == 0U;
    input.trigger_pressed = (input_bits & Trigger_Pin) == 0U;
    input.trigger_allowed = false;
    input.vbus_mv = AppStm32_ReadVbusMv(now);
    return input;
}

bool PlatformMotor_IsEnabled(void)
{
    return HAL_GPIO_ReadPin(En_GPIO_Port, En_Pin) == GPIO_PIN_RESET;
}

bool Platform_Init(void)
{
    HAL_GPIO_WritePin(En_GPIO_Port, En_Pin, GPIO_PIN_RESET);
    PlatformOc_Set(false);
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0U);
    HAL_TIM_PWM_Stop_IT(&htim1, TIM_CHANNEL_1);
    HAL_GPIO_WritePin(Step_GPIO_Port, Step_Pin, GPIO_PIN_RESET);
    AppStm32_AdcInit();

    return BspDisplay_Init();
}

#ifdef APP_DISPLAY_BRINGUP_TEST
static void App_DisplayBringupTest(void)
{
    static const app_color_t colors[] = {
        APP_COLOR_RED, APP_COLOR_GREEN, APP_COLOR_BLUE, APP_COLOR_WHITE
    };

    for (;;)
    {
        for (uint32_t i = 0U; i < 4U; i++)
        {
            PlatformDisplay_FillRect(0, 0, APP_DISPLAY_WIDTH, APP_DISPLAY_HEIGHT,
                                     colors[i]);
            HAL_Delay(1000U);
        }
    }
}
#endif

void App_Init(void)
{
    if (!Platform_Init())
    {
        Error_Handler();
    }
#ifdef APP_DISPLAY_BRINGUP_TEST
    App_DisplayBringupTest();
#else
    uint32_t now = HAL_GetTick();
    app_input_t input = AppStm32_ReadInputs(now);
    app_core_status_t status;

    AppCore_Init(now, &input);
    AppCore_GetStatus(&status);
    UiRuntime_Init(now, input.up_pressed, input.down_pressed,
                   input.ok_pressed, &status);
#endif
}

void App_Process(void)
{
    uint32_t now = HAL_GetTick();
    app_input_t input = AppStm32_ReadInputs(now);
    app_core_status_t status;

    input.trigger_allowed = UiRuntime_AllowsFoot();
    AppCore_Process(now, &input);
    AppCore_GetStatus(&status);
    UiRuntime_Process(now, input.up_pressed, input.down_pressed,
                      input.ok_pressed, &status, AppParams_Get());
}

bool PlatformMotion_Start(uint8_t axis, app_motion_dir_t direction,
                          uint32_t period_ticks)
{
#if APP_AXIS_COUNT > 1U
    if (axis != APP_AXIS_TRANSLATION)
    {
        return false;
    }
#else
    (void)axis;
#endif
    HAL_GPIO_WritePin(Dir_GPIO_Port, Dir_Pin,
                      (direction == APP_MOTION_DIR_POSITIVE) ? GPIO_PIN_SET : GPIO_PIN_RESET);

    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, APP_MOTION_PULSE_WIDTH_TICKS);
    htim1.Instance->ARR = period_ticks - 1U;
    htim1.Instance->EGR = TIM_EGR_UG;
    __HAL_TIM_CLEAR_FLAG(&htim1, TIM_FLAG_UPDATE);
    __HAL_TIM_SET_COUNTER(&htim1, 0U);
    __HAL_TIM_CLEAR_FLAG(&htim1, TIM_FLAG_CC1);

    if (HAL_TIM_PWM_Start_IT(&htim1, TIM_CHANNEL_1) != HAL_OK)
    {
        return false;
    }
    return true;
}

void PlatformMotion_SetPeriod(uint8_t axis, uint32_t period_ticks)
{
    (void)axis;
    htim1.Instance->ARR = period_ticks - 1U;
}

void PlatformMotion_Stop(uint8_t axis)
{
    (void)axis;
    __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 0U);
    HAL_TIM_PWM_Stop_IT(&htim1, TIM_CHANNEL_1);
    HAL_GPIO_WritePin(Step_GPIO_Port, Step_Pin, GPIO_PIN_RESET);
}

bool PlatformMotion_StepIsLow(uint8_t axis)
{
    (void)axis;
    return HAL_GPIO_ReadPin(Step_GPIO_Port, Step_Pin) == GPIO_PIN_RESET;
}

void PlatformOc_Set(bool active)
{
    HAL_GPIO_WritePin(Oc_GPIO_Port, Oc_Pin,
                      active ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool PlatformStorage_Load(app_params_t *params)
{
    memcpy(params, (const void *)PARAMS_FLASH_ADDR, sizeof(*params));
    return true;
}

bool PlatformStorage_Save(const app_params_t *params)
{
    uint8_t bytes[sizeof(app_params_t)];
    uint32_t words = (uint32_t)(sizeof(bytes) / sizeof(uint32_t));
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t page_error = 0U;
    uint32_t irq_state;
    bool ok = true;

    if (AppMotion_IsMoving(APP_AXIS_TRANSLATION))
    {
        return false;
    }

    memcpy(bytes, params, sizeof(*params));

    irq_state = PlatformIrqSave();
    HAL_FLASH_Unlock();
    erase.TypeErase = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = PARAMS_FLASH_PAGE_ADDR;
    erase.NbPages = 1U;
    if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK)
    {
        ok = false;
    }

    for (uint32_t i = 0U; ok && i < words; i++)
    {
        uint32_t word = 0U;
        memcpy(&word, &bytes[i * sizeof(uint32_t)], sizeof(word));
        if (HAL_FLASH_Program(TYPEPROGRAM_WORD,
                              PARAMS_FLASH_ADDR + (i * sizeof(uint32_t)),
                              word) != HAL_OK)
        {
            ok = false;
        }
    }

    HAL_FLASH_Lock();
    PlatformIrqRestore(irq_state);

    if (ok && memcmp((const void *)PARAMS_FLASH_ADDR, bytes, sizeof(bytes)) != 0)
    {
        ok = false;
    }
    return ok;
}

uint32_t PlatformIrqSave(void)
{
    uint32_t state = __get_PRIMASK();
    __disable_irq();
    return state;
}

void PlatformIrqRestore(uint32_t state)
{
    if ((state & 1U) == 0U)
    {
        __enable_irq();
    }
}

void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM1)
    {
        AppMotion_OnPulse(APP_AXIS_TRANSLATION);
    }
}
