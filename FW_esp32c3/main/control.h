#pragma once

/* The control task runs sensors, train logic and gate. Any other task must
 * hold the lock while it uses gate, crossing or settings functions. */

void control_start(void);
void control_lock(void);
void control_unlock(void);
