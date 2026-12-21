#include "vcu.h"
#include "tim.h"

VCU_State_t vcu_state = VCU_STATE_READY; //promini za pokrenit/gasti motor
float duty_pct=0;

//feature 5
void MotorOutput(){
  if(vcu_state == VCU_STATE_ERROR || vcu_state == VCU_STATE_IDLE){
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_RESET);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
  }
  else if(vcu_state == VCU_STATE_READY){
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_10, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_11, GPIO_PIN_RESET);

    duty_pct  = final_power_W / (float)MAX_POWER_W;
    if(duty_pct > 1.0f) duty_pct = 1.0f;
      __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1,(uint32_t)(duty_pct * __HAL_TIM_GET_AUTORELOAD(&htim3)));
  }
}
