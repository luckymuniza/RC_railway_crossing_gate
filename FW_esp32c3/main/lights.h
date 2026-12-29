#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Lights that brighten and dim like bulbs */

typedef enum {
    LIGHT_RED_LEFT,
    LIGHT_RED_RIGHT,
    LIGHT_WHITE,
    LIGHT_COUNT,
} light_id_t;

void lights_init(void);
void light_set(light_id_t id, bool on);
void lights_update(uint32_t dt_us);
