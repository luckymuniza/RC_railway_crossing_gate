/* One track, both directions, but only one direction at a time. The first
 * START sensor gives the direction. Trains leave over the START sensor of the
 * other direction, which must not be taken for a new train. More trains can
 * follow each other in the same direction, they are counted. */

#include <stdio.h>

#include "crossing.h"
#include "passage.h"

static bool active;         /* direction is known, not IDLE */
static passage_t start;
static passage_t stop;
static passage_t leave;     /* START sensor of the other direction */
static int waiting;         /* trains between START and STOP */
static int leaving;         /* trains that reached STOP and have not left yet */

static void reset(void)
{
    active = false;
}

/* The gate is closed while a train is coming or is passing the gate */
static bool gate_needed(void)
{
    return waiting > 0 || stop.busy;
}

static void begin(sensor_id_t start_id, sensor_id_t stop_id, sensor_id_t leave_id)
{
    start = (passage_t){ .sensor = start_id };
    stop = (passage_t){ .sensor = stop_id };
    leave = (passage_t){ .sensor = leave_id };
    waiting = 0;
    leaving = 0;
    active = true;
}

static void follow_trains(void)
{
    /* Incoming trains */
    passage_end(&start);
    if (!gate_needed()) {
        start.busy = false;     /* gate is open: the first edge always counts */
    }
    if (passage_front(&start)) {
        waiting++;
    }

    /* Trains at the gate */
    passage_end(&stop);
    if (waiting > 0 && passage_front(&stop)) {
        waiting--;
        leaving++;
    }

    /* A long train gets here while it is still at the gate */
    if (passage_end(&leave)) {
        leaving--;
    }
    if (leaving > 0) {
        passage_front(&leave);
    }

    if (passage_timed_out(&start) && passage_timed_out(&stop) && passage_timed_out(&leave)) {
        waiting = 0;            /* the train got lost */
        leaving = 0;
        stop.busy = false;
    }
}

static void update(void)
{
    const bool was_needed = active && gate_needed();

    /* IDLE: the first START sensor decides the direction */
    if (!active) {
        if (sensor_activated(SENSOR_START)) {
            begin(SENSOR_START, SENSOR_STOP, SENSOR_START_2);
        } else if (sensor_activated(SENSOR_START_2)) {
            begin(SENSOR_START_2, SENSOR_STOP_2, SENSOR_START);
        } else {
            return;
        }
    }
    follow_trains();

    const bool needed = gate_needed();
    if (needed && !was_needed) {
        crossing_signal_start();
    } else if (!needed && was_needed) {
        crossing_signal_stop();
    }
    /* PRE_IDLE ends when the last train has left the last sensor */
    if (!needed && leaving == 0) {
        active = false;
    }
}

static const char *state_name(void)
{
    static char text[48];

    if (!active) {
        return "IDLE";
    }
    const char *state = stop.busy ? "WAIT_FOR_TRAIN_END"
                      : waiting   ? "WAIT_FOR_TRAIN_FRONT" : "PRE_IDLE";
    const int trains = waiting + leaving;
    if (trains > 1) {
        snprintf(text, sizeof(text), "%s (%d trains)", state, trains);
        return text;
    }
    return state;
}

const crossing_logic_t mode_single_track = { reset, update, state_name };
