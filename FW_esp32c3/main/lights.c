/* Lights on LEDC PWM, 1 kHz. Each light has a level that slowly follows its
 * on/off state, which looks like a bulb warming up and cooling down. */

#include "lights.h"

#include "board_pins.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "settings.h"

#define LIGHT_TIMER     LEDC_TIMER_1
#define LIGHT_BITS      LEDC_TIMER_13_BIT
#define LIGHT_MAX_DUTY  ((1u << LIGHT_BITS) - 1)
#define LEVEL_MAX       1000000

static struct {
    const gpio_num_t pin;
    const ledc_channel_t channel;
    bool on;
    int32_t level;      /* 0..LEVEL_MAX */
    uint32_t duty;
} lights[LIGHT_COUNT] = {
    [LIGHT_RED_LEFT]  = { .pin = PIN_RED_LIGHT_L, .channel = LEDC_CHANNEL_1 },
    [LIGHT_RED_RIGHT] = { .pin = PIN_RED_LIGHT_R, .channel = LEDC_CHANNEL_2 },
    [LIGHT_WHITE]     = { .pin = PIN_WHITE_LIGHT, .channel = LEDC_CHANNEL_3 },
};

void lights_init(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LIGHT_BITS,
        .timer_num = LIGHT_TIMER,
        .freq_hz = 1000,
        .clk_cfg = LEDC_USE_APB_CLK,    /* same clock source as the servo timer */
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    for (int i = 0; i < LIGHT_COUNT; i++) {
        const ledc_channel_config_t channel = {
            .gpio_num = lights[i].pin,
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel = lights[i].channel,
            .timer_sel = LIGHT_TIMER,
            .duty = 0,
        };
        ESP_ERROR_CHECK(ledc_channel_config(&channel));
    }
}

void light_set(light_id_t id, bool on)
{
    lights[id].on = on;
}

/* Change of level in dt for a full fade in fade_ms */
static int32_t fade_step(uint32_t dt_us, int32_t fade_ms)
{
    if (fade_ms == 0 || dt_us >= (uint32_t)fade_ms * 1000) {
        return LEVEL_MAX;
    }
    return dt_us * (LEVEL_MAX / 1000) / fade_ms;
}

void lights_update(uint32_t dt_us)
{
    const int32_t up = fade_step(dt_us, g_settings.fade_up_ms);
    const int32_t down = fade_step(dt_us, g_settings.fade_down_ms);

    for (int i = 0; i < LIGHT_COUNT; i++) {
        /* Move the level one step towards on or off */
        int32_t level = lights[i].level + (lights[i].on ? up : -down);
        level = level < 0 ? 0 : level > LEVEL_MAX ? LEVEL_MAX : level;
        lights[i].level = level;

        /* Squared, because the eye is more sensitive to low brightness */
        const uint32_t duty = (uint64_t)level * level * LIGHT_MAX_DUTY
                              / ((uint64_t)LEVEL_MAX * LEVEL_MAX);
        if (duty != lights[i].duty) {
            lights[i].duty = duty;
            ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, lights[i].channel, duty));
            ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, lights[i].channel));
        }
    }
}
