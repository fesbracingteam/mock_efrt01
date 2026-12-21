#include "vcu.h"
#include "adc.h" 
#include <math.h>

#define TIMEOUT_FOR_CONVERSION  5
#define PEDAL_IMPLAUSIBILITY_TIMEOUT 500U
#define PEDAL_ADC_MAX_VALUE     65535.0f
#define VCU_FAULT_PEDAL_IMPLAUSIBILITY  (1UL << 1)
#define PEDAL_IMPLAUSIBILITY_THRESHOLD  10.0f

volatile float pedal1_pct = 0.0f;
volatile float pedal2_pct = 0.0f;

uint32_t pedal_fault_start_time = 0;
uint8_t pedal_fault_active = 0;

volatile float gas_request = 0.0f;
uint32_t vcu_faults = 0;

//feature 1, triba dodat wheel speed(kad se napravi feature6)
bool PedalSensorRead(void)
{
    HAL_ADC_Start(&hadc1);
    if (HAL_ADC_PollForConversion(&hadc1, TIMEOUT_FOR_CONVERSION) == HAL_OK)
    {
        pedal1_pct = HAL_ADC_GetValue(&hadc1) * (100.0f / PEDAL_ADC_MAX_VALUE); //input 15 PA3

        if (HAL_ADC_PollForConversion(&hadc1, TIMEOUT_FOR_CONVERSION) == HAL_OK)
        {
            pedal2_pct = HAL_ADC_GetValue(&hadc1) * (100.0f / PEDAL_ADC_MAX_VALUE);
        }
        else
        {
            pedal2_pct = 0;
            HAL_ADC_Stop(&hadc1);
            return false;
        }
    }
    else
    {
        pedal1_pct = 0;
        pedal2_pct = 0;
        HAL_ADC_Stop(&hadc1);
        return false;
    }
    HAL_ADC_Stop(&hadc1);
    return true;
}

//feature 2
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
