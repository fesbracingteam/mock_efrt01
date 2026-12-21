/*
 * rtd_led.c
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#include "rtd_led.h"
#include "main.h"

// Privremena testna varijabla dok nema pravog CAN modela
volatile vcu_state_t vcu_state = VCU_STATE_IDLE;

void rtd_led_task_50ms(void) {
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
