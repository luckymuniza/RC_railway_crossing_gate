/* Reads the four sensors, filters short disturbances and finds the edges.
 * A change is accepted after FILTER_SAMPLES equal readings, which is about
 * 6 ms. The RC filter on the board (1k, 1uF) comes on top of it. */

#include "sensors.h"

#include "board_pins.h"
#include "esp_err.h"

#define FILTER_SAMPLES  3               /* equal samples needed to accept a change */
#define CLEAR_MAX_US    (1000 * 1000000u)   /* more than the longest time limit */

static const gpio_num_t pins[SENSOR_COUNT] = {
    [SENSOR_START]   = PIN_SENSOR_START,
    [SENSOR_STOP]    = PIN_SENSOR_STOP,
    [SENSOR_START_2] = PIN_SENSOR_START_2,
    [SENSOR_STOP_2]  = PIN_SENSOR_STOP_2,
};

static struct {
    bool active;
    bool activated;
    uint8_t changed_samples;
    uint32_t clear_us;
} sensors[SENSOR_COUNT];

void sensors_init(void)
{
    /* The board has external 4k7 pull-ups */
    gpio_config_t cfg = { .mode = GPIO_MODE_INPUT };

    for (int i = 0; i < SENSOR_COUNT; i++) {
        cfg.pin_bit_mask |= 1ULL << pins[i];
    }
    ESP_ERROR_CHECK(gpio_config(&cfg));
}

void sensors_update(uint32_t dt_us)
{
    for (int i = 0; i < SENSOR_COUNT; i++) {
        const bool raw = gpio_get_level(pins[i]) == 0;

        /* The edge lives for one update only */
        sensors[i].activated = false;
        if (raw == sensors[i].active) {
            sensors[i].changed_samples = 0;
        /* Different from the accepted state: wait until it is stable */
        } else if (++sensors[i].changed_samples >= FILTER_SAMPLES) {
            sensors[i].changed_samples = 0;
            sensors[i].active = raw;
            sensors[i].activated = raw;
            sensors[i].clear_us = 0;
        }
        /* Measure how long the sensor has been clear */
        if (!sensors[i].active && sensors[i].clear_us < CLEAR_MAX_US) {
            sensors[i].clear_us += dt_us;
        }
    }
}

bool sensor_active(sensor_id_t id)
{
    return sensors[id].active;
}

bool sensor_activated(sensor_id_t id)
{
    return sensors[id].activated;
}

bool sensor_clear_for(sensor_id_t id, uint32_t ms)
{
    return !sensors[id].active && sensors[id].clear_us >= ms * 1000;
}
