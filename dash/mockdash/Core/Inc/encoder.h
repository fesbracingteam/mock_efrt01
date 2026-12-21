/*
 * encoder.h
 *
 *  Created on: 21. pro 2026.
 *      Author: Korisnik
 */

#ifndef INC_ENCODER_H_
#define INC_ENCODER_H_

#include <stdint.h>

typedef enum {
    MAP_ECO = 0,
    MAP_NORMAL = 1,
    MAP_SPORT = 2
} drive_map_t;

extern volatile int8_t map_index;
extern volatile uint8_t encoder_button_pressed;

void encoder_button_task_20ms(void);

#endif /* INC_ENCODER_H_ */
