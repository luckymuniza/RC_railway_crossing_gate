#pragma once

/* Train detection. Decides when the closing gate sequence starts and stops. */

void crossing_update(void);
void crossing_reset(void);              /* back to IDLE and open the gate */
const char *crossing_state_name(void);

/* Called by the modes below */
void crossing_signal_start(void);
void crossing_signal_stop(void);

/* One module per mode */
typedef struct {
    void (*reset)(void);
    void (*update)(void);
    const char *(*state_name)(void);
} crossing_logic_t;

extern const crossing_logic_t mode_one_way;
extern const crossing_logic_t mode_single_track;
extern const crossing_logic_t mode_two_tracks;
