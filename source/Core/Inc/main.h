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
#define En_Pin GPIO_PIN_7
#define En_GPIO_Port GPIOA
#define Dir_Pin GPIO_PIN_5
#define Dir_GPIO_Port GPIOA
#define Oc_Pin GPIO_PIN_6
#define Oc_GPIO_Port GPIOA
#define Step_Pin GPIO_PIN_8
#define Step_GPIO_Port GPIOA
#define Backlight_Pin GPIO_PIN_10
#define Backlight_GPIO_Port GPIOB
#define Up_Pin GPIO_PIN_5
#define Up_GPIO_Port GPIOB
#define Down_Pin GPIO_PIN_6
#define Down_GPIO_Port GPIOB
#define Trig_Pin GPIO_PIN_7
#define Trig_GPIO_Port GPIOB
#define Foot_Pin GPIO_PIN_3
#define Foot_GPIO_Port GPIOA
#define Origin_Pin GPIO_PIN_4
#define Origin_GPIO_Port GPIOA
#define Battery_Pin GPIO_PIN_0
#define Battery_GPIO_Port GPIOA

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

/************************ (C) COPYRIGHT STMicroelectronics *****END OF FILE****/
