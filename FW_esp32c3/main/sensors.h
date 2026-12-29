/* Train sensors. An input is 0 when the sensor is active. Here "active"
 * always means that the sensor sees a train. */

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    SENSOR_START,
    SENSOR_STOP,
    SENSOR_START_2,
    SENSOR_STOP_2,
    SENSOR_COUNT,
} sensor_id_t;

void sensors_init(void);
void sensors_update(uint32_t dt_us);

bool sensor_active(sensor_id_t id);
bool sensor_activated(sensor_id_t id);          /* falling edge, true for one update */
bool sensor_clear_for(sensor_id_t id, uint32_t ms);  /* inactive for at least ms */
