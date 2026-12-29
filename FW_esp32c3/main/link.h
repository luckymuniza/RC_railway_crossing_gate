#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Connection between the two gates. The master decides, the slave follows. */

void link_init(void);
void link_update(uint32_t dt_us);

/* Master: open or close both gates.
 * Slave: test from its own web page, closes only this gate. */
void link_set_closed(bool closed);

bool link_is_slave(void);
const char *link_state_name(void);

/* True once after new settings came from the master, they should be saved */
bool link_take_settings_changed(void);
