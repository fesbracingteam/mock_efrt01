#include "vcu.h"


volatile uint16_t desired_power_W = 0;
volatile float mapped_frac = 0.0f;
volatile float gas_frac = 0.0f;
VCU_MapMode_t map_mode = MAP_NORMAL; //odi vatat od DASHa status


//feature 3
void PowerMaps(){
  gas_frac = gas_request / 100.0f;
  if (gas_frac < 0.0f) gas_frac = 0.0f;
  if (gas_frac > 1.0f) gas_frac = 1.0f;

  if(map_mode == MAP_ECO) 
    mapped_frac = pow(gas_frac, 2); 

  else if(map_mode == MAP_NORMAL)
    mapped_frac = gas_frac ; 

  else if(map_mode == MAP_SPORT) 
    mapped_frac = sqrt(gas_frac); 

  else{
    gas_frac = 0;
    mapped_frac = 0;
  }
  desired_power_W = mapped_frac * MAX_POWER_W;
}
