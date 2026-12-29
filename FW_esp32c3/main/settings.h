/* All values that can be changed on the web page.
 * To add a new one: add a line to SETTINGS_LIST and a field to index.html.
 * Storing, range checks and the web interface then work automatically.
 *
 * mode              which train logic is used, see crossing_mode_t
 * train_end_ms      sensor must be clear this long before the train has passed
 * train_limit_ms    lost train: back to IDLE after this time, 0 = off
 * fade_up_ms        bulb effect, time from dark to full light
 * fade_down_ms      bulb effect, time from full light to dark
 * switch_pct        where in the sound the red lights change over
 * close_delay_ms    red lights and sound before the gate starts to move
 * servo_move_ms     time of the whole gate movement
 * servo_up_us       servo pulse for the open gate
 * servo_down_us     servo pulse for the closed gate (may be smaller than up)
 * mute_closed       1 = no sound while the gate is closed
 * white_period_ms   flashing period of the white light
 * volume_pct        volume, max 85 for the 1 W / 8 ohm speaker */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    MODE_ONE_WAY = 0,       /* one track, one direction */
    MODE_SINGLE_TRACK = 1,  /* one track, both directions */
    MODE_TWO_TRACKS = 2,    /* two tracks, one direction each */
} crossing_mode_t;

/* X(name, min, max, default). The name is also the NVS key (max 15 chars)
 * and the name used by the web page. */
#define SETTINGS_LIST(X) \
    X(mode,             0,     2,    0) \
    X(train_end_ms,   100, 20000, 2000) \
    X(train_limit_ms,   0, 600000, 60000) \
    X(fade_up_ms,       0,   500,  150) \
    X(fade_down_ms,     0,   500,  350) \
    X(switch_pct,      10,    90,   50) \
    X(close_delay_ms,   0, 10000, 3000) \
    X(servo_move_ms,  500, 10000, 3000) \
    X(servo_up_us,    600,  2400, 1400) \
    X(servo_down_us,  600,  2400, 1600) \
    X(mute_closed,      0,     1,    0) \
    X(white_period_ms, 200, 10000, 1500) \
    X(volume_pct,       0,   100,   40)

typedef struct {
#define X(name, min, max, def) int32_t name;
    SETTINGS_LIST(X)
#undef X
} settings_t;

extern settings_t g_settings;

void settings_load(void);
bool settings_save(void);

/* Generic access for the web page */
size_t settings_count(void);
const char *settings_name(size_t index);
int32_t settings_get(size_t index);
bool settings_set(size_t index, int32_t value);  /* false if out of range */
