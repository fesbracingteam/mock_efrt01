/*
 * rtd_led.h
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#ifndef INC_RTD_LED_H_
#define INC_RTD_LED_H_
#include <stdint.h>

typedef enum {
    VCU_STATE_INIT = 0,
    VCU_STATE_IDLE,
    VCU_STATE_READY,
    VCU_STATE_ERROR
} vcu_state_t;

extern volatile vcu_state_t vcu_state;

void rtd_led_task_50ms(void);

#endif /* INC_RTD_LED_H_ */
