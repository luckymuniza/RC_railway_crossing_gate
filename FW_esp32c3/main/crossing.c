/* Selects the train logic by the setting "mode" and passes its decisions
 * to the gate. The three modes are independent modules with the same interface. */

#include "crossing.h"

#include "link.h"
#include "settings.h"

static const crossing_logic_t *current;     /* NULL in the slave */

static const crossing_logic_t *selected(void)
{
    switch (g_settings.mode) {
    case MODE_SINGLE_TRACK: return &mode_single_track;
    case MODE_TWO_TRACKS:   return &mode_two_tracks;
    default:                return &mode_one_way;
    }
}

/* The link passes the decision to this gate and to the second one */
void crossing_signal_start(void)
{
    link_set_closed(true);
}

void crossing_signal_stop(void)
{
    link_set_closed(false);
}

void crossing_reset(void)
{
    if (!link_is_slave()) {
        current = selected();
        current->reset();
    }
    crossing_signal_stop();
}

void crossing_update(void)
{
    if (link_is_slave()) {
        current = NULL;     /* the slave has no sensors */
        return;
    }
    /* First run, or the mode was changed on the web page */
    if (current != selected()) {
        crossing_reset();
    }
    current->update();
}

const char *crossing_state_name(void)
{
    return current ? current->state_name() : "SLAVE, follows the master";
}
