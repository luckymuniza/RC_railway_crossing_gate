/* Two tracks, one direction each. The first train closes the gate,
 * the last one opens it. */

#include <stdio.h>

#include "crossing.h"
#include "train_tracker.h"

static train_tracker_t tracks[2] = {
    { .start.sensor = SENSOR_START,   .stop.sensor = SENSOR_STOP },
    { .start.sensor = SENSOR_START_2, .stop.sensor = SENSOR_STOP_2 },
};

static bool both_idle(void)
{
    return tracker_is_idle(&tracks[0]) && tracker_is_idle(&tracks[1]);
}

static void reset(void)
{
    tracker_reset(&tracks[0]);
    tracker_reset(&tracks[1]);
}

static void update(void)
{
    const bool was_idle = both_idle();

    tracker_update(&tracks[0]);
    tracker_update(&tracks[1]);

    const bool idle = both_idle();
    /* The gate opens only when both tracks are empty */
    if (was_idle && !idle) {
        crossing_signal_start();
    } else if (!was_idle && idle) {
        crossing_signal_stop();
    }
}

static const char *state_name(void)
{
    static char text[104];
    char first[48], second[48];

    tracker_describe(&tracks[0], first, sizeof(first));
    tracker_describe(&tracks[1], second, sizeof(second));
    snprintf(text, sizeof(text), "1: %s, 2: %s", first, second);
    return text;
}

const crossing_logic_t mode_two_tracks = { reset, update, state_name };
