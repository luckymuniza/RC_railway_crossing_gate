#pragma once

#include <stdint.h>

#define SERVO_LIMIT_MIN_US  600
#define SERVO_LIMIT_MAX_US  2400

void servo_init(int pulse_us);
/* Call periodically: moves towards the target with a limited speed */
void servo_move(int target_us, int speed_us_per_s, uint32_t dt_us);
int servo_get_us(void);
