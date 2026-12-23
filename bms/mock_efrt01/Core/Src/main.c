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
#include "mock.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <math.h>
#include <stdbool.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum
{
  IDLE = 0,
  READY = 1,
  ERR = 2  /* ERR because ERROR is taken by HAL */
} BmsState;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
         /* Feature-4 : limit power*/

#define PACK_CAPACITY_WH 5.0f
#define MIN_DISCHARGE_TIME_S 30.0f
#define MAX_POWER_W 1000.0f

        /* Feature-5 : state machine*/
        
#define RELAY_ON GPIO_PIN_SET
#define RELAY_OFF GPIO_PIN_RESET

        /* Feature-6 : CAN Watchdog*/

#define VCU_TIMEOUT_MS 150
#define VCU_WATCHDOG_ENABLE 1 /* 1 - Watchdog active | 0 - Watchdog inactive */

        /* Feature-7 : CAN communication*/

#define CAN_LOOPBACK 0
#define CS_LOW()   HAL_GPIO_WritePin(CAN_CS_GPIO_Port, CAN_CS_Pin, GPIO_PIN_RESET)
#define CS_HIGH()  HAL_GPIO_WritePin(CAN_CS_GPIO_Port, CAN_CS_Pin, GPIO_PIN_SET)

        /* Feature-1 : Sensor Readings*/

#define INA219_ADDR        (0x40U << 1)
#define INA219_CURRENT_LSB 0.0001f
#define CURRENT_SCALE      2000.0f

        /* Feature-2 : Fault Bits*/

#define F_OVERVOLTAGE      (1U << 0)
#define F_UNDERVOLTAGE     (1U << 1)
#define F_OVERTEMPERATURE  (1U << 2)
#define F_OVERCURRENT      (1U << 3)
#define F_VCU_TIMEOUT      (1U << 4)
#define F_SOC_CRITICAL     (1U << 5)

#define OVERVOLTAGE_V      55.0f
#define UNDERVOLTAGE_V     10.0f
#define OVERTEMPERATURE_C  60.0f
#define OVERCURRENT_A      50.0f
#define CRITICAL_SOC       5.0f
#define PACK_CAPACITY_WH   5.0f
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
DMA_HandleTypeDef hdma_adc1;

I2C_HandleTypeDef hi2c1;

SPI_HandleTypeDef hspi2;

/* USER CODE BEGIN PV */
BmsState bms_state = IDLE;
float soc = 80.0f;
float power_limit = 0.0f;

uint8_t bms_faults = 0;

uint32_t last_vcu_rx_tick = 0;

uint8_t can_ok = 0;  
uint8_t can_stat = 0; 
uint32_t can_rx_count = 0; 
uint16_t can_power_request = 0;
uint8_t fake_vcu = 1;

volatile uint16_t adc_dma[2];
float pack_voltage;
float pack_current;
float pack_power;
float pack_temp;
bool pack_temp_valid;
static uint32_t last_sensor_tick;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI2_Init(void);
/* USER CODE BEGIN PFP */
static void sensors_init(void);
static void read_sensors(void);
static void check_faults(void);
static void update_soc(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void sensors_init(void)
{
  uint8_t cfg[2] = {0x39, 0x9F};
  uint8_t cal[2] = {0x10, 0x00};

  HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma, 2);

  HAL_I2C_Mem_Write(&hi2c1, INA219_ADDR, 0x00, I2C_MEMADD_SIZE_8BIT, cfg, 2, 10);
  HAL_I2C_Mem_Write(&hi2c1, INA219_ADDR, 0x05, I2C_MEMADD_SIZE_8BIT, cal, 2, 10);

  last_sensor_tick = HAL_GetTick();
}

       /*Feature-3 : Methode for SoC changing */

static void update_soc(void)
{
  if (bms_state == IDLE)
  {
    soc += 0.05f;
  }
  else if (bms_state == READY)
  {
    float delta = (pack_power * 0.1f) / (PACK_CAPACITY_WH * 3600.0f) * 100.0f;
    soc -= delta;
  }

  if (soc < 0.0f) soc = 0.0f;
  if (soc > 100.0f) soc = 100.0f;
}
      /* Feature-2 : Methode for fault checking */

static void set_state(BmsState new_state);

static void check_faults(void)
{
  uint8_t faults = 0;

  if (pack_voltage > OVERVOLTAGE_V) faults |= F_OVERVOLTAGE;
  if (pack_voltage < UNDERVOLTAGE_V) faults |= F_UNDERVOLTAGE;
  if (!pack_temp_valid || pack_temp > OVERTEMPERATURE_C) faults |= F_OVERTEMPERATURE;
  if (pack_current > OVERCURRENT_A) faults |= F_OVERCURRENT;
  if (soc < CRITICAL_SOC) faults |= F_SOC_CRITICAL;

  if (bms_state == IDLE)
  {
    bms_faults = faults;
    if (bms_faults & F_SOC_CRITICAL) set_state(ERR);
  }
  else if (bms_state == READY)
  {
    bms_faults |= faults;
    if (bms_faults != 0) set_state(ERR);
  }
}

        /* Feature-1 : Methode for sensor readings */

static void read_sensors(void)
{
  uint8_t data[2];
  int16_t raw_current = 0;

  pack_voltage = adc_dma[0] * (60.0f / 4095.0f);

  if (HAL_I2C_Mem_Read(&hi2c1, INA219_ADDR, 0x04, I2C_MEMADD_SIZE_8BIT, data, 2, 10) == HAL_OK)
  {
    raw_current = (int16_t)((data[0] << 8) | data[1]);
  }
  pack_current = raw_current * INA219_CURRENT_LSB * CURRENT_SCALE;
  pack_power = pack_voltage * pack_current;

  if (adc_dma[1] == 0 || adc_dma[1] >= 4095)
  {
    pack_temp_valid = false;
    pack_temp = 0.0f;
  }
  else
  {
    float r_ntc = 10000.0f * adc_dma[1] / (4095.0f - adc_dma[1]);
    float inv_t = 1.0f / 298.15f + logf(r_ntc / 10000.0f) / 3950.0f;

    pack_temp = 1.0f / inv_t - 273.15f;
    pack_temp_valid = true;
  }

  check_faults();
}

       /*Feature-4 : Methode for calculating and updating power_limit */
static void update_power_limit(void)
{
  float energy_J = (soc / 100.0f) * PACK_CAPACITY_WH * 3600.0f;

  power_limit = energy_J / MIN_DISCHARGE_TIME_S;

  if (power_limit > MAX_POWER_W)
  {
    power_limit = MAX_POWER_W;
  }

  if (bms_state == ERR)
  {
    power_limit = 0.0f;
  }
}

       /* Feature-5 : Methode for setting state in state machine */

static void set_state(BmsState new_state)
{
  bms_state = new_state;

  GPIO_PinState relay  = RELAY_OFF;
  if (new_state == READY){
       relay = RELAY_ON;
  }

  HAL_GPIO_WritePin(AIR_POS_GPIO_Port, AIR_POS_Pin, relay);
  HAL_GPIO_WritePin(AIR_NEG_GPIO_Port, AIR_NEG_Pin, relay);

  if (new_state == READY) last_vcu_rx_tick = HAL_GetTick(); /* Watchdog Reset */


}

     /* Feature-5 : Methode for handling button press - on button press go to READY if in IDLE - on button press go to IDLE && clear faults if in ERR*/

static void on_button_press(void){
  
  if(bms_state == IDLE && bms_faults == 0){
    set_state(READY);
  }

  else if(bms_state == ERR){
    bms_faults = 0;
    set_state(IDLE);
  }
}

     /* Feature-5 : Methode for button debouncing */

static void poll_button(void){

  static uint8_t low_count = 0;

  if (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET)
  {
    if(low_count < 2)
    {
      low_count++;
      if(low_count == 2)
      {
        on_button_press();
      }
    }
  }

  else
  {
    low_count = 0;
  }
}

        /* Feature-5 : Methode for LED2 control */

static void update_led(void){

  static uint32_t last_led_tick = 0;

  if(bms_state == READY)
  {
    HAL_GPIO_WritePin(LD2_GPIO_Port,LD2_Pin, GPIO_PIN_SET);
    return;
  }

  uint32_t tick100 = 100;
  uint32_t tick500 = 500;

  if(bms_state == ERR)
  {
    if(HAL_GetTick() - last_led_tick >= tick100)
    {
      last_led_tick = HAL_GetTick();
      HAL_GPIO_TogglePin(LD2_GPIO_Port,LD2_Pin);
    }
  }

   if(bms_state == IDLE)
  {
    if(HAL_GetTick() - last_led_tick >= tick500)
    {
      last_led_tick = HAL_GetTick();
      HAL_GPIO_TogglePin(LD2_GPIO_Port,LD2_Pin);
    }
  }

}

          /* Methode for Watchdog check */

static void check_watchdog(void){

  if(bms_state != READY)  /* Watchdog functional only in state == READY */
  {
    return ;
  }

  if(HAL_GetTick() - last_vcu_rx_tick > VCU_TIMEOUT_MS)
  {
    bms_faults |=F_VCU_TIMEOUT;
  }
}

      /*FEATURE 7 - CAN COMMUNICATION - Drivers*/

static void mcp_write_n(uint8_t reg, uint8_t *data, uint8_t len)
{
  uint8_t hdr[2] = {0x02, reg};                    
  CS_LOW();
  HAL_SPI_Transmit(&hspi2, hdr, 2, 10);
  HAL_SPI_Transmit(&hspi2, data, len, 10);
  CS_HIGH();
}

static void mcp_write(uint8_t reg, uint8_t value)
{
  mcp_write_n(reg, &value, 1);
}

static void mcp_read_n(uint8_t reg, uint8_t *data, uint8_t len)
{
  uint8_t hdr[2] = {0x03, reg};                   
  CS_LOW();
  HAL_SPI_Transmit(&hspi2, hdr, 2, 10);
  HAL_SPI_Receive(&hspi2, data, len, 10);
  CS_HIGH();
}

static uint8_t mcp_read(uint8_t reg)
{
  uint8_t value = 0;
  mcp_read_n(reg, &value, 1);
  return value;
}

static void mcp_command(uint8_t cmd)               
{
  CS_LOW();
  HAL_SPI_Transmit(&hspi2, &cmd, 1, 10);
  CS_HIGH();
}

static void mcp_clear_flag(uint8_t flag)           
{
  uint8_t msg[4] = {0x05, 0x2C, flag, 0x00};
  CS_LOW();
  HAL_SPI_Transmit(&hspi2, msg, 4, 10);
  CS_HIGH();
}

static void mcp_set_id(uint8_t reg, uint16_t id)  
{
  uint8_t d[4] = {id >> 3, (id & 0x07) << 5, 0, 0};
  mcp_write_n(reg, d, 4);
}

static uint8_t mcp_init(void)
{
  uint8_t mode = CAN_LOOPBACK ? 0x40 : 0x00;       

  CS_HIGH();
  mcp_command(0xC0);                             
  HAL_Delay(10);
  can_stat = mcp_read(0x0E);                      
  if ((can_stat & 0xE0) != 0x80) return 0;         

  mcp_write(0x2A, 0x00);                           
  mcp_write(0x29, 0x91);                           
  mcp_write(0x28, 0x01);                           

  mcp_set_id(0x20, 0x7FF);                         
  mcp_set_id(0x24, 0x7FF);                         

  const uint8_t filters[6] = {0x00, 0x04, 0x08, 0x10, 0x14, 0x18};
  for (int i = 0; i < 6; i++) mcp_set_id(filters[i], 0x200);   

  mcp_write(0x60, 0x00);                          
  mcp_write(0x70, 0x00);                           

  mcp_write(0x0F, mode);                           
  HAL_Delay(10);
  return (mcp_read(0x0E) & 0xE0) == mode;
}

static void can_send(uint8_t buf, uint16_t id, uint8_t *data)
{
  uint8_t ctrl = 0x30 + 0x10 * buf;                
  if (mcp_read(ctrl) & 0x08) return;               

  uint8_t f[13] = {id >> 3, (id & 0x07) << 5, 0, 0, 8};   
  for (int i = 0; i < 8; i++) f[5 + i] = data[i];

  mcp_write_n(ctrl + 1, f, 13);
  mcp_command(0x80 | (1 << buf));                  
}

static void handle_rx(uint8_t reg, uint8_t flag);   

static void can_receive(void)
{
  uint8_t flags = mcp_read(0x2C);                  
  if (flags & 0x01) handle_rx(0x61, 0x01);         
  if (flags & 0x02) handle_rx(0x71, 0x02);         
}
  

     /*Methods CAN COMMUNICATION*/

    /* Method for sending messages*/

static void send_bms_messages(void)
{
  uint8_t d[8];                                     

  /* ---- 0x100 BMS_STATUS ---- */

  struct mock_bms_status_t st = {0};                // DBC structure
  st.bms_state   = bms_state;
  st.air_state   = (bms_state == READY) ? 1 : 0;    
  st.soc         = mock_bms_status_soc_encode((double)soc + 0.05);             
  st.power_limit = mock_bms_status_power_limit_encode((double)power_limit);
  st.pack_temp   = mock_bms_status_pack_temp_encode((double)pack_temp + 0.5); 
  st.bms_faults  = bms_faults;
  mock_bms_status_pack(d, &st, sizeof(d));          
  can_send(0, MOCK_BMS_STATUS_FRAME_ID, d);

  /* ---- 0x101 BMS_MEASUREMENTS ---- */

  struct mock_bms_measurements_t ms = {0};
  ms.pack_voltage = mock_bms_measurements_pack_voltage_encode((double)pack_voltage + 0.05);
  ms.pack_current = mock_bms_measurements_pack_current_encode((double)pack_current + 0.05);
  ms.pack_power   = mock_bms_measurements_pack_power_encode((double)(pack_voltage * pack_current));
  mock_bms_measurements_pack(d, &ms, sizeof(d));
  can_send(1, MOCK_BMS_MEASUREMENTS_FRAME_ID, d);
}

static void handle_rx(uint8_t reg, uint8_t flag)
{
  uint8_t f[13];
  mcp_read_n(reg, f, 13);                           
  mcp_clear_flag(flag);                            

  uint16_t id = (f[0] << 3) | (f[1] >> 5);          
  if (id == MOCK_VCU_STATUS_FRAME_ID && (f[4] & 0x0F) == MOCK_VCU_STATUS_LENGTH)
  {
    struct mock_vcu_status_t v;
    mock_vcu_status_unpack(&v, &f[5], 8);           
    can_power_request = v.power_request;            
    last_vcu_rx_tick = HAL_GetTick();               
    can_rx_count++;
  }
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
  MX_DMA_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_SPI2_Init();
  /* USER CODE BEGIN 2 */
  set_state(IDLE);
  can_ok = mcp_init();
  sensors_init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  
    static uint32_t last_can_tick = 0;

    can_receive();

    if(HAL_GetTick() - last_can_tick >= 100)
    {
      last_can_tick = HAL_GetTick();
      send_bms_messages();
    }
  
    #if CAN_LOOPBACK 
      if(fake_vcu)
      {
        uint8_t test[8] = {0,0,0,0,0,0,0x04,0xD2};
        can_send(2,0x200,test);
      }
    #endif
  

    static uint32_t last_power_tick = 0;

    if (HAL_GetTick() - last_power_tick >= 100)
    {
      last_power_tick = HAL_GetTick();
      update_power_limit();
    }

    static uint32_t last_wdg_tick = 0;

    if (VCU_WATCHDOG_ENABLE && HAL_GetTick() - last_wdg_tick >= 50)
    {
      last_wdg_tick = HAL_GetTick();
      check_watchdog();
    }

    static uint32_t last_button_tick = 0;

    if(HAL_GetTick() - last_button_tick >= 20)
    {
      last_button_tick = HAL_GetTick();
      poll_button();
    }

    update_led();
    uint32_t now = HAL_GetTick();
    if (now - last_sensor_tick >= 50U)
    {
      last_sensor_tick = now;
      read_sensors();
    }

    static uint32_t last_soc_tick = 0;
    if (now - last_soc_tick >= 100U)
    {
      last_soc_tick = now;
      update_soc();
    }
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

  /** Configure the main internal regulator output voltage
   */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
   * in the RCC_OscInitTypeDef structure.
   */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 180;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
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
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
 * @brief ADC1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Configure the global features of the ADC (Clock, Resolution, Data Alignment and number of conversion)
   */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = ENABLE;
  hadc1.Init.ContinuousConvMode = ENABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 2;
  hadc1.Init.DMAContinuousRequests = ENABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure for the selected ADC regular channel its corresponding rank in the sequencer and its sample time.
   */
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure for the selected ADC regular channel its corresponding rank in the sequencer and its sample time.
  */
  sConfig.Channel = ADC_CHANNEL_4;
  sConfig.Rank = 2;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */
}

/**
 * @brief I2C1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */
}

/**
 * @brief SPI2 Initialization Function
 * @param None
 * @retval None
 */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_SOFT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_8;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */
}

/**
  * @brief Enable DMA controller clock
  * @param None
  * @retval None
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA2_CLK_ENABLE();

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, AIR_POS_Pin | AIR_NEG_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(CAN_CS_GPIO_Port, CAN_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : AIR_POS_Pin AIR_NEG_Pin */
  GPIO_InitStruct.Pin = AIR_POS_Pin | AIR_NEG_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : USART_TX_Pin USART_RX_Pin */
  GPIO_InitStruct.Pin = USART_TX_Pin | USART_RX_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  GPIO_InitStruct.Alternate = GPIO_AF7_USART2;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : CAN_INT_Pin */
  GPIO_InitStruct.Pin = CAN_INT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(CAN_INT_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : CAN_CS_Pin */
  GPIO_InitStruct.Pin = CAN_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(CAN_CS_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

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
