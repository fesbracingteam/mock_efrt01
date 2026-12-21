/*
 * encoder.c
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#include "encoder.h"
#include "main.h"

volatile int8_t map_index = 0; // 0 = ECO, 1 = NORMAL, 2 = SPORT
volatile uint8_t encoder_button_pressed = 0;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == GPIO_PIN_0) {
        if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_3) == GPIO_PIN_RESET) {
            if (map_index < 2) {
                map_index++;
            }
        } else {
            if (map_index > 0) {
                map_index--;
            }
        }
    }
}

void encoder_button_task_20ms(void) {
    static uint8_t last_state = GPIO_PIN_SET; // pretpostavka: pull-up (stisnuto = RESET)
    uint8_t current_state = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_2);

    if (current_state == GPIO_PIN_RESET && last_state == GPIO_PIN_SET) {
        encoder_button_pressed = 1U;
    }
    last_state = current_state;
}
