/*
 * oled_ui.c
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#include "oled_ui.h"
#include "encoder.h"
#include "rtd_led.h"

volatile oled_ui_state_t oled_ui = {
    .map_name = "ECO",
    .vcu_name = "IDLE",
    .button_flag = 0U,
    .update_count = 0U
};

static const char* map_index_to_str(int8_t idx) {
    switch (idx) {
        case MAP_NORMAL: return "NORMAL";
        case MAP_SPORT:  return "SPORT";
        case MAP_ECO:
        default:         return "ECO";
    }
}

static const char* vcu_state_to_str(vcu_state_t state) {
    switch (state) {
        case VCU_STATE_INIT:  return "INIT";
        case VCU_STATE_READY: return "READY";
        case VCU_STATE_ERROR: return "ERROR";
        case VCU_STATE_IDLE:
        default:              return "IDLE";
    }
}

void oled_task_100ms(void) {
    oled_ui.map_name = map_index_to_str(map_index);
    oled_ui.vcu_name = vcu_state_to_str(vcu_state);

    if (encoder_button_pressed != 0U) {
        oled_ui.button_flag = 1U;
        encoder_button_pressed = 0U;
    }

    oled_ui.update_count++;
}
