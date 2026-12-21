#include "vcu.h"

volatile uint16_t bms_power_limit_W = 1000; // skupit iz BMS
volatile uint8_t bms_state = BMS_STATE_READY;
volatile uint16_t final_power_W = 0;

//feature 4
void PowerLimiter(){
    if (bms_state == BMS_STATE_READY)
    {
        if (desired_power_W < bms_power_limit_W)
        {
            final_power_W = desired_power_W;
        }
        else
        {
            final_power_W = bms_power_limit_W;
        }
    }
    else
    {
        final_power_W = 0;
    }
}
