#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Closing gate sequence: lights, sound and servo */

void gate_start(void);
void gate_stop(void);
void gate_update(uint32_t dt_us);
bool gate_is_open(void);            /* idle, white light is flashing */
const char *gate_state_name(void);

/* Manual servo movement for finding the up and down positions */
bool gate_jog(int delta_us);        /* false while the sequence runs */
void gate_jog_end(void);
