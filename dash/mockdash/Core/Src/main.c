/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "eth.h"
#include "i2c.h"
#include "spi.h"
#include "usart.h"
#include "usb_otg.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
typedef enum {
    MAP_ECO = 0,
    MAP_NORMAL = 1,
    MAP_SPORT = 2
} drive_map_t;

volatile int8_t map_index = 0; // 0 = ECO, 1 = NORMAL, 2 = SPORT
volatile uint8_t encoder_button_pressed = 0;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == GPIO_PIN_0) {
        if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_3) == GPIO_PIN_RESET) {
            if (map_index < 2) {
                map_index++;
            }
        } else {
            if (map_index > 0) {
                map_index--;
            }
        }
    }
}

static void encoder_button_task_20ms(void) {
    static uint8_t last_state = GPIO_PIN_SET; // pretpostavka: pull-up (stisnuto = RESET)
    uint8_t current_state = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_2);

    if (current_state == GPIO_PIN_RESET && last_state == GPIO_PIN_SET) {
        encoder_button_pressed = 1U;
    }
    last_state = current_state;
}

// === FEATURE 4: RTD LED (PB10) ===
typedef enum {
    VCU_STATE_INIT = 0,
    VCU_STATE_IDLE,
    VCU_STATE_READY,
    VCU_STATE_ERROR
} vcu_state_t;

// Privremena testna varijabla dok nema pravog CAN modela
volatile vcu_state_t vcu_state = VCU_STATE_IDLE;

static void rtd_led_task_50ms(void) {
    static vcu_state_t prev_vcu_state = VCU_STATE_IDLE;
    static uint32_t rtd_start_tick = 0;
    static uint32_t rtd_duration_ms = 0;
    static uint8_t rtd_active = 0;

    uint32_t now = HAL_GetTick();

    if (vcu_state != prev_vcu_state) {
        if (vcu_state == VCU_STATE_READY) {
            rtd_start_tick = now;
            rtd_duration_ms = 2000U;
            rtd_active = 1U;
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
        } else if (vcu_state == VCU_STATE_ERROR) {
            rtd_start_tick = now;
            rtd_duration_ms = 200U;
            rtd_active = 1U;
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
        }
        prev_vcu_state = vcu_state;
    }

    if (rtd_active && ((now - rtd_start_tick) >= rtd_duration_ms)) {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
        rtd_active = 0U;
    }
}
// == Feature 5 ==
typedef struct {
    const char *map_name;
    const char *vcu_name;
    uint8_t button_flag;
    uint32_t update_count;
} oled_ui_state_t;

volatile oled_ui_state_t oled_ui = {
    .map_name = "ECO",
    .vcu_name = "IDLE",
    .button_flag = 0U,
    .update_count = 0U
};

static const char* map_index_to_str(int8_t idx) {
    switch (idx) {
        case MAP_NORMAL: return "NORMAL";
        case MAP_SPORT:  return "SPORT";
        case MAP_ECO:
        default:         return "ECO";
    }
}

static const char* vcu_state_to_str(vcu_state_t st) {
    switch (st) {
        case VCU_STATE_INIT:  return "INIT";
        case VCU_STATE_READY: return "READY";
        case VCU_STATE_ERROR: return "ERROR";
        case VCU_STATE_IDLE:
        default:              return "IDLE";
    }
}

static void oled_task_100ms(void) {
    static int8_t last_map = -1;
    static vcu_state_t last_vcu = (vcu_state_t)(-1);
    static uint8_t last_btn = 0xFFU;

    int8_t cur_map = map_index;
    vcu_state_t cur_vcu = vcu_state;
    uint8_t cur_btn = encoder_button_pressed;

    if ((cur_map != last_map) || (cur_vcu != last_vcu) || (cur_btn != last_btn)) {
        last_map = cur_map;
        last_vcu = cur_vcu;
        last_btn = cur_btn;

        oled_ui.map_name = map_index_to_str(cur_map);
        oled_ui.vcu_name = vcu_state_to_str(cur_vcu);
        oled_ui.button_flag = cur_btn;
        oled_ui.update_count++;

    }
}
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ETH_Init();
  MX_I2C2_Init();
  MX_SPI3_Init();
  MX_USART3_UART_Init();
  MX_USB_OTG_FS_PCD_Init();
  /* USER CODE BEGIN 2 */

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
	  uint32_t now = HAL_GetTick();

	      static uint32_t last_btn_poll = 0;
	      if ((now - last_btn_poll) >= 20U) {
	          last_btn_poll = now;
	          encoder_button_task_20ms();
	      }

	      static uint32_t last_rtd_poll = 0;
	      if ((now - last_rtd_poll) >= 50U) {
	          last_rtd_poll = now;
	          rtd_led_task_50ms();
	      }
	      static uint32_t last_oled_poll = 0;
	          if ((now - last_oled_poll) >= 100U) {
	              last_oled_poll = now;
	              oled_task_100ms();
	          }
    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure LSE Drive Capability
  */
  HAL_PWR_EnableBkUpAccess();

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 216;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 9;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Activate the Over-Drive mode
  */
  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0x87;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM6 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
