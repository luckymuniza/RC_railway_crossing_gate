/* Program start and the button.
 *
 * The work is divided into tasks:
 *   control  every 2 ms: sensors -> train logic -> link -> gate (control.c)
 *   audio    sends the sound to the amplifier (audio.c)
 *   httpd    serves the web page, only while the AP is on (web.c)
 *   main     this file, starts everything and then watches the button */

/* Railway crossing gate */

#include <stdbool.h>

#include "audio.h"
#include "board_pins.h"
#include "control.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lights.h"
#include "link.h"
#include "radio.h"
#include "sensors.h"
#include "servo.h"
#include "settings.h"
#include "web.h"

#define BUTTON_POLL_MS  20

static void button_init(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << PIN_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
}

void app_main(void)
{
    lights_init();      /* first: two of the lights are on during reset */
    /* Settings must be loaded before the modules that use them */
    settings_load();
    sensors_init();
    servo_init(g_settings.servo_up_us);
    audio_init();
    button_init();
    radio_init();
    /* From here on the gate works by itself */
    control_start();

    /* The button switches the access point on and off */
    bool was_pressed = false;
    while (1) {
        const bool pressed = gpio_get_level(PIN_BUTTON) == 0;
        /* Only the moment of pressing counts, not holding */
        if (pressed && !was_pressed) {
            if (web_is_running()) {
                web_stop();
            } else {
                web_start();
            }
        }
        was_pressed = pressed;

        /* The slave got new settings from the master. Saved here, because the
         * control task must not wait for the flash. */
        control_lock();
        const bool save = link_take_settings_changed();
        control_unlock();
        if (save) {
            settings_save();
        }
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}
