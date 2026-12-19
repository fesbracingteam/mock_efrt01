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
#include "adc.h"
#include "fdcan.h"
#include "tim.h"
#include "gpio.h"
#include <math.h>
#include <stdint.h>

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define PEDAL_1_GPIO_Port GPIOA
#define PEDAL_1_Pin       GPIO_PIN_0

#define PEDAL_2_GPIO_Port GPIOA
#define PEDAL_2_Pin       GPIO_PIN_3

#define PEDAL_ADC_MAX_VALUE       65535.0f

#define PEDAL1_ADC_MIN            0.0f
#define PEDAL1_ADC_MAX            65535.0f

#define PEDAL2_ADC_MIN            0.0f
#define PEDAL2_ADC_MAX            65535.0f

typedef enum 
{ VCU_STATE_IDLE = 0, 
  VCU_STATE_READY, 
  VCU_STATE_ERROR 
 }VCU_State_t;

#define MAX_POWER_W               1000

typedef enum
{
    VCU_STATE_INIT = 0,
    VCU_STATE_IDLE,
    VCU_STATE_ACTIVE,
    VCU_STATE_ERROR
} VCU_State_t;

typedef enum 
{ MAP_ECO = 0, 
  MAP_NORMAL, 
  MAP_SPORT 
} VCU_MapMode_t;


/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

#define PEDAL_IMPLAUSIBILITY_THRESHOLD  10.0f
#define PEDAL_IMPLAUSIBILITY_TIMEOUT    500U

#define VCU_FAULT_PEDAL_IMPLAUSIBILITY  (1UL << 1)

static uint32_t pedal_fault_start_time = 0;
static uint8_t pedal_fault_active = 0;

float pedal1_pct = 0.0f;
float pedal2_pct = 0.0f;

float gas_request = 0.0f;//volotile bi trialo bit ja msln

uint32_t vcu_faults = 0;

uint32_t pedal1_raw = 0;
uint32_t pedal2_raw = 0;

uint32_t last_pedal_check = 0U;

volatile uint16_t desired_power_W = 0;
volatile uint8_t  map_mode = 1;

VCU_State_t vcu_state = VCU_STATE_INIT;
volatile uint8_t bms_state = 0;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */
uint8_t Pedal_ReadSensors(void);
void Pedal_ImplausibilityCheck(void);
void Pedal_ConvertToPercentage(void);
void MotorOutput(void);
static void sensor_read(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
uint8_t Pedal_ReadSensors(void)
{
    if (HAL_ADC_Start(&hadc1) != HAL_OK)
    {
        gas_request = 0.0f;
        return 0U;
    }

    // Rank 1 = ADC_CHANNEL_15 = PEDAL_2
    if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        gas_request = 0.0f;
        return 0U;
    }

    pedal2_raw = HAL_ADC_GetValue(&hadc1);

    // Rank 2 = ADC_CHANNEL_16 = PEDAL_1
    if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK)
    {
        HAL_ADC_Stop(&hadc1);
        gas_request = 0.0f;
        return 0U;
    }

    pedal1_raw = HAL_ADC_GetValue(&hadc1);

    HAL_ADC_Stop(&hadc1);
    return 1U;
}

void Pedal_ImplausibilityCheck(void)
{
    if (vcu_state == VCU_STATE_ERROR)
    {
        gas_request = 0.0f;
        return;
    }

    uint32_t current_time = HAL_GetTick();
    float delta_pct = fabsf(pedal1_pct - pedal2_pct);

    if (delta_pct > PEDAL_IMPLAUSIBILITY_THRESHOLD)
    {
        vcu_faults |= VCU_FAULT_PEDAL_IMPLAUSIBILITY;
        gas_request = 0.0f;

        if (pedal_fault_active == 0U)
        {
            pedal_fault_active = 1U;
            pedal_fault_start_time = current_time;
        }

        if ((current_time - pedal_fault_start_time) >= PEDAL_IMPLAUSIBILITY_TIMEOUT)
        {
            vcu_state = VCU_STATE_ERROR;
        }
    }
    else
    {
        pedal_fault_active = 0U;
        pedal_fault_start_time = 0U;

        vcu_faults &= ~VCU_FAULT_PEDAL_IMPLAUSIBILITY;
        gas_request = (pedal1_pct + pedal2_pct) / 2.0f;
    }
}

void Pedal_ConvertToPercentage(void)
{
    if ((PEDAL1_ADC_MAX <= PEDAL1_ADC_MIN) ||
        (PEDAL2_ADC_MAX <= PEDAL2_ADC_MIN))
    {
        pedal1_pct = 0.0f;
        pedal2_pct = 0.0f;
        gas_request = 0.0f;
        return;
    }

    pedal1_pct = ((float)pedal1_raw - PEDAL1_ADC_MIN) /
                 (PEDAL1_ADC_MAX - PEDAL1_ADC_MIN) * 100.0f;

    pedal2_pct = ((float)pedal2_raw - PEDAL2_ADC_MIN) /
                 (PEDAL2_ADC_MAX - PEDAL2_ADC_MIN) * 100.0f;

    if (pedal1_pct < 0.0f) pedal1_pct = 0.0f;
    if (pedal1_pct > 100.0f) pedal1_pct = 100.0f;

    if (pedal2_pct < 0.0f) pedal2_pct = 0.0f;
    if (pedal2_pct > 100.0f) pedal2_pct = 100.0f;
}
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
  MX_ADC1_Init();
  MX_FDCAN1_Init();
  MX_TIM3_Init();
  MX_TIM4_Init();
  /* USER CODE BEGIN 2 */
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
  //HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET, ADC_SINGLE_ENDED);
  uint32_t last_sensor_read = HAL_GetTick();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    uint32_t current_time = HAL_GetTick();
    if (HAL_GetTick() - last_sensor_read >= 50)
      {
          last_sensor_read = HAL_GetTick();
          sensor_read();
      }

    if ((current_time - last_pedal_check) >= 50U){
      last_pedal_check = current_time;
      
      if (Pedal_ReadSensors() == 1U)
      {
          Pedal_ConvertToPercentage();
          Pedal_ImplausibilityCheck();
      }
      else
      {
          gas_request = 0.0f;
      }
      PowerMaps();
      MotorOutput();
    }
    /* USER CODE END WHILE */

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

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 9;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOMEDIUM;
  RCC_OscInitStruct.PLL.PLLFRACN = 3072;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV1;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
static void SetState(VCU_State_t s)
{
  vcu_state = s;
  if (s != VCU_STATE_READY) MotorStop();     
}

static uint8_t Button_Pressed(void)          
{
  static uint32_t last_tick = 0;
  static GPIO_PinState last = GPIO_PIN_RESET, stable = GPIO_PIN_RESET;
  uint8_t pressed = 0;

  if (HAL_GetTick() - last_tick < 20) return 0;
  last_tick = HAL_GetTick();

  GPIO_PinState now = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13);
  if (now == last && now != stable)          
  {
    stable = now;
    if (stable == GPIO_PIN_SET) pressed = 1; 
  }
  last = now;
  return pressed;
}

void StateMachine(void)
{
  uint8_t pressed = Button_Pressed();

  if (vcu_state == VCU_STATE_READY && bms_state == BMS_STATE_ERROR)
    vcu_faults |= VCU_FAULT_BMS_ERROR;

  switch (vcu_state)
  {
    case VCU_STATE_IDLE:
      if (vcu_faults & VCU_FAULT_BMS_TIMEOUT)
        SetState(VCU_STATE_ERROR);
      else if (pressed && bms_state == BMS_STATE_READY)
        SetState(VCU_STATE_READY);
      break;

    case VCU_STATE_READY:
      if (vcu_faults & (VCU_FAULT_BMS_ERROR | VCU_FAULT_BMS_TIMEOUT))
        SetState(VCU_STATE_ERROR);
      break;

    case VCU_STATE_ERROR:
      if (pressed)
      {
        vcu_faults = 0;
        SetState(VCU_STATE_IDLE);
      }
      break;
  }
}

void Leds_Update(void)
{
  uint32_t now = HAL_GetTick();
  uint32_t t = now % 1000;
  uint8_t ld2;

  switch (map_mode)
  {
    case MAP_ECO:   ld2 = (t < 500); break;                           
    case MAP_SPORT: ld2 = (t < 100) || (t >= 200 && t < 300); break;  
    default:        ld2 = 1; break;                                  
  }

  HAL_GPIO_WritePin(LD1_GPIO_Port, LD1_Pin,
      vcu_state == VCU_STATE_READY ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, ld2 ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin,
      (vcu_state == VCU_STATE_ERROR && ((now / 100) % 2)) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}



void PowerMaps(){
  HAL_ADC_Start(&hadc1);
  
  if(HAL_ADC_PollForConversion(&hadc1, 5) == HAL_OK){
    gas_frac = HAL_ADC_GetValue(&hadc1) / 100.0f;

    if(requested_map == 0) 
      mapped_frac = pow(gas_frac, 2); //ECO

    else if(requested_map == 1)
      mapped_frac = gas_frac ; //NORMAL

    else 
      mapped_frac = sqrt(gas_frac); //SPORT
  }
  else{
    gas_frac = 0;
    mapped_frac = 0;
  }

  HAL_ADC_Stop(&hadc1);
  desired_power_W = mapped_frac * MAX_POWER_W;
}

//feature 5
void MotorOutput(){

  uint16_t final_power_W = 500; //change when other features are implemented

  if(vcu_state == VCU_STATE_ERROR || vcu_state == VCU_STATE_IDLE){
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_RESET);
  }

  else if(vcu_state == VCU_STATE_ACTIVE){
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_RESET);

    float frac = final_power_W / (float)MAX_POWER_W;
    if(frac > 1.0f) frac = 1.0f;
      __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1,(uint32_t)(frac * __HAL_TIM_GET_AUTORELOAD(&htim3)));
    
  }
//feature 1
static void sensor_read(void)
{
    HAL_ADC_Start(&hadc1);

    if (HAL_ADC_PollForConversion(&hadc1, 5) == HAL_OK)
    {
        pedal1_pct = HAL_ADC_GetValue(&hadc1) * (100.0f / 65535.0f);

        if (HAL_ADC_PollForConversion(&hadc1, 5) == HAL_OK)
        {
            pedal2_pct = HAL_ADC_GetValue(&hadc1) * (100.0f / 65535.0f);
        }
        else
        {
            pedal2_pct = 0;
        }
    }
    else
    {
        pedal1_pct = 0;
        pedal2_pct = 0;
    }
    HAL_ADC_Stop(&hadc1);
}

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
