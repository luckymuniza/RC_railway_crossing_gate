#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "passage.h"

/* Follows trains on a one-way track: START sensor, gate, STOP sensor.
 * More trains can follow each other, they are counted. */

typedef struct {
    passage_t start;
    passage_t stop;
    int waiting;        /* trains between START and STOP */
} train_tracker_t;

void tracker_reset(train_tracker_t *t);
void tracker_update(train_tracker_t *t);
bool tracker_is_idle(const train_tracker_t *t);
void tracker_describe(const train_tracker_t *t, char *text, size_t size);
