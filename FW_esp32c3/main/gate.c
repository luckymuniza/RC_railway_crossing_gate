/* Closing gate sequence:
 *
 *   OPEN -> WARNING -> CLOSING -> CLOSED -> OPENING -> FINISHING -> OPEN
 *
 *   gate_start()  OPEN, FINISHING -> WARNING, OPENING -> CLOSING
 *   gate_stop()   WARNING, CLOSING, CLOSED -> OPENING
 *   JOG           manual servo movement from the web page, only when open
 *
 * Lights and servo follow from the state in every update, so they are right
 * also when the sequence is interrupted at any moment. */

#include "gate.h"

#include <stdlib.h>

#include "audio.h"
#include "lights.h"
#include "servo.h"
#include "settings.h"

#define JOG_SPEED_US_PER_S  1000

static enum {
    OPEN,       /* white light flashing */
    WARNING,    /* red lights and sound, gate still up */
    CLOSING,
    CLOSED,
    OPENING,
    FINISHING,  /* gate is up, the last flashing period ends */
    JOG,
} state;

/* Position in the flashing period of the white light */
static uint32_t white_time_us;
/* Servo position wanted by the web page */
static int jog_us;
/* Time spent in WARNING */
static uint32_t warning_us;

static bool sequence_runs(void)
{
    return state != OPEN && state != JOG;
}

void gate_start(void)
{
    switch (state) {
    case OPEN:
    case JOG:
    case FINISHING:
        audio_start();
        audio_mute(false);
        warning_us = 0;
        state = WARNING;
        break;
    case OPENING:
        state = CLOSING;    /* already warned, close again at once */
        break;
    case WARNING:
    case CLOSING:
    case CLOSED:
        break;
    }
}

void gate_stop(void)
{
    if (state == WARNING || state == CLOSING || state == CLOSED) {
        audio_mute(false);
        state = OPENING;
    }
}

bool gate_is_open(void)
{
    return !sequence_runs();
}

bool gate_jog(int delta_us)
{
    if (sequence_runs()) {
        return false;
    }
    if (state != JOG) {
        jog_us = servo_get_us();
        state = JOG;
    }
    jog_us += delta_us;
    if (jog_us < SERVO_LIMIT_MIN_US) {
        jog_us = SERVO_LIMIT_MIN_US;
    } else if (jog_us > SERVO_LIMIT_MAX_US) {
        jog_us = SERVO_LIMIT_MAX_US;
    }
    return true;
}

void gate_jog_end(void)
{
    if (state == JOG) {
        state = OPEN;
    }
}

/* The servo goes to the position that belongs to the state */
static void update_servo(uint32_t dt_us)
{
    int range = abs((int)(g_settings.servo_up_us - g_settings.servo_down_us));
    if (range < 50) {
        range = 50;     /* keep moving when both positions are almost equal */
    }
    int target = g_settings.servo_up_us;
    int speed = range * 1000 / g_settings.servo_move_ms;    /* us per second */

    if (state == CLOSING || state == CLOSED) {
        target = g_settings.servo_down_us;
    } else if (state == JOG) {
        target = jog_us;
        speed = JOG_SPEED_US_PER_S;
    }
    servo_move(target, speed, dt_us);
}

/* Decides which light is on. The bulb effect is made in lights.c */
static void update_lights(uint32_t dt_us)
{
    bool left = false;
    bool right = false;
    bool white = false;

    if (sequence_runs()) {
        /* The flashing period is the sound itself, so they cannot drift apart */
        uint32_t position, length;
        audio_get_position(&position, &length);
        left = position < length / 100 * g_settings.switch_pct;
        right = !left;
        white_time_us = 0;
    } else {
        const uint32_t period_us = g_settings.white_period_ms * 1000;
        white_time_us = (white_time_us + dt_us) % period_us;
        white = white_time_us < period_us / 2;
    }
    light_set(LIGHT_RED_LEFT, left);
    light_set(LIGHT_RED_RIGHT, right);
    light_set(LIGHT_WHITE, white);
    lights_update(dt_us);
}

/* One step of the sequence, called every 2 ms */
void gate_update(uint32_t dt_us)
{
    update_servo(dt_us);

    switch (state) {
    case WARNING:
        warning_us += dt_us;
        if (warning_us >= (uint32_t)g_settings.close_delay_ms * 1000) {
            state = CLOSING;
        }
        break;
    case CLOSING:
        if (servo_get_us() == g_settings.servo_down_us) {
            state = CLOSED;
        }
        break;
    case CLOSED:
        /* Muted sound keeps running, because it gives the rhythm to the lights */
        audio_mute(g_settings.mute_closed);
        break;
    case OPENING:
        audio_mute(false);
        if (servo_get_us() == g_settings.servo_up_us) {
            audio_finish();
            state = FINISHING;
        }
        break;
    case FINISHING:
        /* The sound stops at its end, so the last flashing period is complete */
        if (!audio_is_playing()) {
            state = OPEN;
        }
        break;
    case OPEN:
    case JOG:
        break;
    }

    update_lights(dt_us);
}

const char *gate_state_name(void)
{
    static const char *const names[] = {
        [OPEN] = "OPEN",
        [WARNING] = "WARNING",
        [CLOSING] = "CLOSING",
        [CLOSED] = "CLOSED",
        [OPENING] = "OPENING",
        [FINISHING] = "FINISHING",
        [JOG] = "SERVO SETUP",
    };
    return names[state];
}
