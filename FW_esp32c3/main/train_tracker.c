/* Train logic for one one-way track. It is used once by mode_one_way and
 * twice by mode_two_tracks.
 *
 *   IDLE                  waiting = 0, stop not busy
 *   WAIT_FOR_TRAIN_FRONT  waiting > 0, train is between START and STOP
 *   WAIT_FOR_TRAIN_END    stop busy, train is passing the STOP sensor
 *
 * The states are not stored, they follow from the counters. */

#include "train_tracker.h"

#include <stdio.h>

void tracker_reset(train_tracker_t *t)
{
    t->start.busy = false;
    t->stop.busy = false;
    t->waiting = 0;
}

bool tracker_is_idle(const train_tracker_t *t)
{
    return t->waiting == 0 && !t->stop.busy;
}

void tracker_update(train_tracker_t *t)
{
    /* START sensor: count the trains that come in */
    passage_end(&t->start);
    if (tracker_is_idle(t)) {
        t->start.busy = false;      /* in IDLE the first edge always counts */
    }
    if (passage_front(&t->start)) {
        t->waiting++;
    }

    /* STOP sensor: the train has reached the gate */
    passage_end(&t->stop);
    if (t->waiting > 0 && passage_front(&t->stop)) {
        t->waiting--;
    }

    if (!tracker_is_idle(t) && passage_timed_out(&t->start) && passage_timed_out(&t->stop)) {
        tracker_reset(t);           /* the train got lost */
    }
}

void tracker_describe(const train_tracker_t *t, char *text, size_t size)
{
    const int trains = t->waiting + t->stop.busy;
    const char *state = t->stop.busy ? "WAIT_FOR_TRAIN_END"
                      : t->waiting   ? "WAIT_FOR_TRAIN_FRONT" : "IDLE";

    if (trains > 1) {
        snprintf(text, size, "%s (%d trains)", state, trains);
    } else {
        snprintf(text, size, "%s", state);
    }
}
