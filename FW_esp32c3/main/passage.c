/* Turns the flickering signal of one sensor into two clean events:
 * front of a train arrived, and the whole train has passed. */

#include "passage.h"

#include "settings.h"

bool passage_front(passage_t *p)
{
    if (p->busy || !sensor_activated(p->sensor)) {
        return false;
    }
    p->busy = true;
    return true;
}

bool passage_end(passage_t *p)
{
    if (!p->busy || !sensor_clear_for(p->sensor, g_settings.train_end_ms)) {
        return false;
    }
    p->busy = false;
    return true;
}

bool passage_timed_out(const passage_t *p)
{
    int32_t limit = g_settings.train_limit_ms;

    if (limit == 0) {
        return false;
    }
    /* A limit shorter than the train end time would cut normal trains */
    if (limit < g_settings.train_end_ms) {
        limit = g_settings.train_end_ms;
    }
    return sensor_clear_for(p->sensor, limit);
}
