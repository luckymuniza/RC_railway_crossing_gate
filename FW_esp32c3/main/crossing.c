/* Selects the train logic by the setting "mode" and passes its decisions
 * to the gate. The three modes are independent modules with the same interface. */

#include "crossing.h"

#include "gate.h"
#include "settings.h"

static const crossing_logic_t *current;

static const crossing_logic_t *selected(void)
{
    switch (g_settings.mode) {
    case MODE_SINGLE_TRACK: return &mode_single_track;
    case MODE_TWO_TRACKS:   return &mode_two_tracks;
    default:                return &mode_one_way;
    }
}

/* The second gate will be informed from these two functions */
void crossing_signal_start(void)
{
    gate_start();
}

void crossing_signal_stop(void)
{
    gate_stop();
}

void crossing_reset(void)
{
    current = selected();
    current->reset();
    crossing_signal_stop();
}

void crossing_update(void)
{
    /* First run, or the mode was changed on the web page */
    if (current != selected()) {
        crossing_reset();
    }
    current->update();
}

const char *crossing_state_name(void)
{
    return current ? current->state_name() : "";
}
