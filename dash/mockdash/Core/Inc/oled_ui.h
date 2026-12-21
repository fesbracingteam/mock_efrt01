/*
 * oled_ui.h
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#ifndef INC_OLED_UI_H_
#define INC_OLED_UI_H_

#include <stdint.h>

typedef struct {
    const char *map_name;
    const char *vcu_name;
    uint8_t button_flag;
    uint32_t update_count;
} oled_ui_state_t;

extern volatile oled_ui_state_t oled_ui;

void oled_task_100ms(void);

#endif /* INC_OLED_UI_H_ */
