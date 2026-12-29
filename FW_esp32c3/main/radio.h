#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Short messages between the gates over ESP-NOW. WiFi is on all the time,
 * the access point for the web page is added to it when needed. */

#define RADIO_CHANNEL   1       /* also used by the access point */
#define RADIO_MAX_SIZE  128

void radio_init(void);
void radio_send(const void *data, size_t size);     /* to everybody, does not wait */
/* Takes one received message, false if there is none of this size */
bool radio_receive(void *data, size_t size);
