/* Connection between the two gates.
 *
 * The master repeats a message with the wanted state (open or closed) and
 * all shared settings, so lost messages and restarts correct themselves.
 *
 * To start both gates at the same moment, the master does not act at once. It
 * announces the change START_DELAY_US ahead, several times, each time with the
 * remaining time. Both gates act when it runs out, also if some of the
 * messages were lost.
 *
 * The slave sends short reports too, only to show the connection on the page. */

#include "link.h"

#include <assert.h>
#include <stddef.h>

#include "crossing.h"
#include "gate.h"
#include "radio.h"
#include "settings.h"

#define START_DELAY_US   60000
#define FAST_PERIOD_US   10000      /* while a change is announced and shortly after */
#define FAST_TIME_US     300000
#define MASTER_PERIOD_US 200000
#define SLAVE_PERIOD_US  1000000
#define PEER_LOST_US     3000000    /* only for the status on the master's page */
#define AGE_MAX_US       100000000

enum { ROLE_MASTER = 0, ROLE_SLAVE = 1 };

typedef struct {
    uint32_t id;            /* differs when the firmware has other settings */
    uint8_t pair_number;
    uint8_t role;
    uint8_t closed;
    uint8_t reserved;
    uint32_t delay_us;      /* time left until "closed" becomes valid */
    int32_t settings[SETTINGS_TOTAL];
} message_t;

static_assert(sizeof(message_t) <= RADIO_MAX_SIZE, "message is too long");

static uint32_t message_id;
static int32_t current_role;

static bool closed;             /* state of this gate, as ordered */
static bool next_closed;        /* becomes valid after delay_us */
static uint32_t delay_us;
static bool test_closed;        /* slave: closed from its own page */

static uint32_t send_wait_us;
static uint32_t fast_left_us;   /* master: how long to send fast */
static uint32_t peer_age_us;    /* since the last message of the other gate */
static uint32_t rival_age_us;   /* since a message of a gate with the same role */
static bool settings_changed;

static uint32_t minus(uint32_t a, uint32_t b)
{
    return a > b ? a - b : 0;
}

static void add_age(uint32_t *age, uint32_t dt_us)
{
    if (*age < AGE_MAX_US) {
        *age += dt_us;
    }
}

static void reset(void)
{
    current_role = g_settings.role;
    closed = false;
    next_closed = false;
    test_closed = false;
    delay_us = 0;
    send_wait_us = 0;
    fast_left_us = 0;
    peer_age_us = AGE_MAX_US;
    rival_age_us = AGE_MAX_US;
}

void link_init(void)
{
    /* FNV hash of the names of all settings */
    message_id = 2166136261u;
    for (size_t i = 0; i < settings_count(); i++) {
        for (const char *c = settings_name(i); *c; c++) {
            message_id = (message_id ^ (uint8_t)*c) * 16777619u;
        }
    }
    reset();
}

bool link_is_slave(void)
{
    return g_settings.role == ROLE_SLAVE;
}

static bool peer_lost(void)
{
    return peer_age_us >= (link_is_slave() ? (uint32_t)g_settings.link_lost_ms * 1000
                                           : PEER_LOST_US);
}

void link_set_closed(bool value)
{
    if (link_is_slave()) {
        test_closed = value;
    } else if (value != next_closed) {
        next_closed = value;
        delay_us = START_DELAY_US;
        send_wait_us = 0;       /* announce it now */
        fast_left_us = FAST_TIME_US;
    }
}

static void take_settings(const message_t *msg)
{
    for (size_t i = 0; i < settings_count(); i++) {
        if (settings_is_shared(i) && msg->settings[i] != settings_get(i) &&
            settings_set(i, msg->settings[i])) {
            settings_changed = true;
        }
    }
}

static void receive(void)
{
    message_t msg;

    while (radio_receive(&msg, sizeof(msg))) {
        if (msg.id != message_id || msg.pair_number != g_settings.pair_number) {
            continue;           /* another crossing or other firmware */
        }
        if (msg.role == g_settings.role) {
            rival_age_us = 0;
            continue;
        }
        peer_age_us = 0;
        if (link_is_slave()) {
            next_closed = msg.closed;
            delay_us = msg.delay_us <= START_DELAY_US ? msg.delay_us : 0;
            take_settings(&msg);
        }
    }
}

static void send(void)
{
    message_t msg = {
        .id = message_id,
        .pair_number = g_settings.pair_number,
        .role = g_settings.role,
        .closed = next_closed,
        .delay_us = delay_us,
    };
    for (size_t i = 0; i < settings_count(); i++) {
        msg.settings[i] = settings_is_shared(i) ? settings_get(i) : 0;
    }
    radio_send(&msg, sizeof(msg));
}

void link_update(uint32_t dt_us)
{
    if (current_role != g_settings.role) {
        reset();
    }

    add_age(&peer_age_us, dt_us);
    add_age(&rival_age_us, dt_us);
    delay_us = minus(delay_us, dt_us);
    send_wait_us = minus(send_wait_us, dt_us);
    fast_left_us = minus(fast_left_us, dt_us);
    receive();

    if (link_is_slave() && peer_lost()) {
        next_closed = false;    /* signal lost: open and go to IDLE */
        delay_us = 0;
    }
    if (delay_us == 0 && closed != next_closed) {
        closed = next_closed;
        if (!closed) {
            test_closed = false;
        }
    }

    /* Repeating the same order has no effect on the gate */
    if (closed || test_closed) {
        gate_start();
    } else {
        gate_stop();
    }

    if (send_wait_us == 0) {
        send();
        send_wait_us = link_is_slave() ? SLAVE_PERIOD_US
                     : fast_left_us > 0 ? FAST_PERIOD_US : MASTER_PERIOD_US;
    }
}

const char *link_state_name(void)
{
    if (rival_age_us < PEER_LOST_US) {
        return link_is_slave() ? "ERROR: the other gate is also slave"
                               : "ERROR: the other gate is also master";
    }
    return peer_lost() ? "no signal" : "connected";
}

bool link_take_settings_changed(void)
{
    const bool result = settings_changed;
    settings_changed = false;
    return result;
}
