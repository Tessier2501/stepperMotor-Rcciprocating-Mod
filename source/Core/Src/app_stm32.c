#include "app.h"
#include "app_core.h"
#include "app_platform.h"
#include "app_view.h"
#include "bsp_st7735.h"
#include "main.h"
#include "tim.h"

#include <string.h>

#define PARAMS_FLASH_PAGE_ADDR     0x0800FC00UL
#define PARAMS_FLASH_ADDR          (PARAMS_FLASH_PAGE_ADDR + 0x100UL)
#define BATTERY_ADC_CHANNEL        8U
#define BATTERY_ADC_SAMPLES        4U
#define BATTERY_SAMPLE_PERIOD_MS   100U
#define BATTERY_ADC_REF_MV         3145U
#define BATTERY_DIVIDER            11U
#define BATTERY_ADC_MAX            4095U

_Static_assert(((uint64_t)BATTERY_ADC_MAX * BATTERY_ADC_REF_MV * BATTERY_DIVIDER) <=
               UINT32_MAX, "battery conversion overflow");

static uint16_t s_battery_mv;
static uint32_t s_battery_sample_ms;
static bool s_battery_valid;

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
    ADC1->SQR3 = BATTERY_ADC_CHANNEL;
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

static uint16_t AppStm32_ReadBatteryMv(uint32_t now)
{
    uint32_t sum = 0U;
    uint32_t raw;

    if (!s_battery_valid ||
        (uint32_t)(now - s_battery_sample_ms) >= BATTERY_SAMPLE_PERIOD_MS)
    {
        for (uint32_t i = 0U; i < BATTERY_ADC_SAMPLES; i++)
        {
            sum += AppStm32_ReadAdcRaw();
        }
        raw = sum / BATTERY_ADC_SAMPLES;
        s_battery_mv = (uint16_t)((raw * BATTERY_ADC_REF_MV * BATTERY_DIVIDER) /
                                  BATTERY_ADC_MAX);
        s_battery_sample_ms = now;
        s_battery_valid = true;
    }
    return s_battery_mv;
}

static app_input_t AppStm32_ReadInputs(void)
{
    app_input_t input;

    input.up_pressed = HAL_GPIO_ReadPin(Up_GPIO_Port, Up_Pin) == GPIO_PIN_RESET;
    input.down_pressed = HAL_GPIO_ReadPin(Down_GPIO_Port, Down_Pin) == GPIO_PIN_RESET;
    input.trig_pressed = HAL_GPIO_ReadPin(Trig_GPIO_Port, Trig_Pin) == GPIO_PIN_RESET;
    input.origin_active = HAL_GPIO_ReadPin(Origin_GPIO_Port, Origin_Pin) == GPIO_PIN_RESET;
    input.foot_pressed = HAL_GPIO_ReadPin(Foot_GPIO_Port, Foot_Pin) == GPIO_PIN_RESET;
    input.battery_mv = AppStm32_ReadBatteryMv(HAL_GetTick());
    return input;
}

bool Platform_Init(void)
{
    HAL_GPIO_WritePin(En_GPIO_Port, En_Pin, GPIO_PIN_RESET);
    PlatformOc_Set(false);
    HAL_TIM_PWM_Stop_IT(&htim1, TIM_CHANNEL_1);
    AppStm32_AdcInit();

    return BspDisplay_Init();
}

#ifdef APP_LCD_BRINGUP_TEST
static void App_LcdBringupTest(void)
{
    static const ui_color_t colors[] = {
        UI_COLOR_RED, UI_COLOR_GREEN, (ui_color_t)0x001FU, UI_COLOR_WHITE
    };

    for (;;)
    {
        for (uint32_t i = 0U; i < 4U; i++)
        {
            PlatformDisplay_FillRect(0, 0, APP_VIEW_WIDTH, APP_VIEW_HEIGHT,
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
#ifdef APP_LCD_BRINGUP_TEST
    App_LcdBringupTest();
#else
    app_input_t input = AppStm32_ReadInputs();
    AppCore_Init(HAL_GetTick(), &input);
#endif
}

void App_Process(void)
{
    app_input_t input = AppStm32_ReadInputs();
    AppCore_Process(HAL_GetTick(), &input);
}

bool PlatformMotion_Start(app_motion_dir_t direction, uint32_t period_ticks)
{
    HAL_GPIO_WritePin(Dir_GPIO_Port, Dir_Pin,
                      (direction == APP_MOTION_DIR_UP) ? GPIO_PIN_SET : GPIO_PIN_RESET);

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

void PlatformMotion_SetPeriod(uint32_t period_ticks)
{
    htim1.Instance->ARR = period_ticks - 1U;
}

void PlatformMotion_Stop(void)
{
    HAL_TIM_PWM_Stop_IT(&htim1, TIM_CHANNEL_1);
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

    memset(bytes, 0, sizeof(bytes));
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
        AppCore_OnPulse();
    }
}
