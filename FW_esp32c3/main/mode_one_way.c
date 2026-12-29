/* One track, trains go in one direction only. Uses START and STOP. */

#include "crossing.h"
#include "train_tracker.h"

static train_tracker_t track = {
    .start.sensor = SENSOR_START,
    .stop.sensor = SENSOR_STOP,
};

static void reset(void)
{
    tracker_reset(&track);
}

static void update(void)
{
    const bool was_idle = tracker_is_idle(&track);

    tracker_update(&track);

    const bool idle = tracker_is_idle(&track);
    /* Tell the gate only about the changes: first train in, last train out */
    if (was_idle && !idle) {
        crossing_signal_start();
    } else if (!was_idle && idle) {
        crossing_signal_stop();
    }
}

static const char *state_name(void)
{
    static char text[48];
    tracker_describe(&track, text, sizeof(text));
    return text;
}

const crossing_logic_t mode_one_way = { reset, update, state_name };
