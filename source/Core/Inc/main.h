/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * <h2><center>&copy; Copyright (c) 2024 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under BSD 3-Clause license,
  * the "License"; You may not use this file except in compliance with the
  * License. You may obtain a copy of the License at:
  *                        opensource.org/licenses/BSD-3-Clause
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "app_config.h"
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define LCD_BLK_Pin GPIO_PIN_2
#define LCD_BLK_GPIO_Port GPIOA
#define LCD_CS_Pin GPIO_PIN_3
#define LCD_CS_GPIO_Port GPIOA
#define LCD_DC_Pin GPIO_PIN_4
#define LCD_DC_GPIO_Port GPIOA
#define LCD_SCK_Pin GPIO_PIN_5
#define LCD_SCK_GPIO_Port GPIOA
#define LCD_RESET_Pin GPIO_PIN_6
#define LCD_RESET_GPIO_Port GPIOA
#define LCD_SDA_Pin GPIO_PIN_7
#define LCD_SDA_GPIO_Port GPIOA
#define Step_Pin GPIO_PIN_8
#define Step_GPIO_Port GPIOA
#define Dir_Pin GPIO_PIN_9
#define Dir_GPIO_Port GPIOA
#define En_Pin GPIO_PIN_10
#define En_GPIO_Port GPIOA
#define Oc_Pin GPIO_PIN_11
#define Oc_GPIO_Port GPIOA
#if APP_AXIS_COUNT > 1U
#define Step2_Pin GPIO_PIN_0
#define Step2_GPIO_Port GPIOA
#define Dir2_Pin GPIO_PIN_12
#define Dir2_GPIO_Port GPIOA
#define En2_Pin GPIO_PIN_15
#define En2_GPIO_Port GPIOA
#endif
#define Vbus_Pin GPIO_PIN_0
#define Vbus_GPIO_Port GPIOB
#define Limit_Pin GPIO_PIN_3
#define Limit_GPIO_Port GPIOB
#if APP_AXIS_COUNT > 1U
#define Limit2_Pin GPIO_PIN_1
#define Limit2_GPIO_Port GPIOB
#endif
#define Trigger_Pin GPIO_PIN_4
#define Trigger_GPIO_Port GPIOB
#define Up_Pin GPIO_PIN_5
#define Up_GPIO_Port GPIOB
#define Down_Pin GPIO_PIN_6
#define Down_GPIO_Port GPIOB
#define Ok_Pin GPIO_PIN_7
#define Ok_GPIO_Port GPIOB

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
