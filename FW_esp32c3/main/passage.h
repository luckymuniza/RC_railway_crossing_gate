#pragma once

#include <stdbool.h>

#include "sensors.h"

/* One train passing one sensor. Gaps between wagons shorter than train_end_ms
 * belong to the same train. */

typedef struct {
    sensor_id_t sensor;
    bool busy;          /* a train is passing */
} passage_t;

bool passage_front(passage_t *p);   /* true once, when a new train arrives */
bool passage_end(passage_t *p);     /* true once, when the train has passed */

/* Nothing happened on the sensor for the time limit (never if it is off) */
bool passage_timed_out(const passage_t *p);
