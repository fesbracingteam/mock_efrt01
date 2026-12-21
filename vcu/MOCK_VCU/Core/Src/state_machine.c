#include "vcu.h"

uint8_t pressed=0;


//feature 7
/*
void StateMachine(void)
{
  pressed = Button_Pressed();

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
      if (vcu_faults & (VCU_FAULT_BMS_ERROR | VCU_FAULT_BMS_TIMEOUT)) //dovrsit, nisu deklarirane ovae dvi var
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

void SetState(VCU_State_t s)
{
  vcu_state = s;
  if (s != VCU_STATE_READY) MotorStop();     
}

uint8_t Button_Pressed(void)
{
  static uint32_t last_tick = 0;
  static GPIO_PinState last = GPIO_PIN_RESET, stable = GPIO_PIN_RESET;
  uint8_t pressed = 0;

  if (HAL_GetTick() - last_tick < 20) 
    return 0;
    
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
*/
