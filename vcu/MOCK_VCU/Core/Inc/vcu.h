#ifndef VCU_H
#define VCU_H

#include "main.h"
#include <stdint.h>
#include <stdbool.h>


#define MAX_POWER_W               1000
 
#define BMS_STATE_READY           1     
#define BMS_STATE_ERROR           2

#define VCU_FAULT_BMS_TIMEOUT     (1UL << 2)
#define VCU_FAULT_BMS_ERROR       (1UL << 3)

typedef enum 
{ VCU_STATE_IDLE = 0, 
  VCU_STATE_READY, 
  VCU_STATE_ERROR 
} VCU_State_t;

typedef enum 
{ MAP_ECO = 0, 
  MAP_NORMAL, 
  MAP_SPORT 
} VCU_MapMode_t;

extern  volatile float gas_request;
extern  uint32_t vcu_faults;
extern volatile uint16_t desired_power_W;
extern volatile uint16_t final_power_W;

extern  VCU_State_t vcu_state;
extern  VCU_MapMode_t map_mode;
extern  volatile uint8_t bms_state;

//feature 1
bool PedalSensorRead(void);

//feature 2
void Pedal_ImplausibilityCheck(void);
void Pedal_ConvertToPercentage(void);

//feature 3
void PowerMaps(void);

//feature 4
void PowerLimiter(void);
//feature 5
void MotorOutput(void);

//feature 6

//feature 7
void StateMachine(void);
void Leds_Update(void);
void SetState(VCU_State_t s);
//feature 8

//feature 9
#endif 
