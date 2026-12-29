#pragma once

#include <stdbool.h>

/* WiFi access point with the configuration page */

void web_init(void);
void web_start(void);
void web_stop(void);
bool web_is_running(void);
