/* Servo on LEDC PWM, 50 Hz. The pulse width sets the position.
 * servo_move() changes it in small steps, which gives the slow movement. The
 * position is kept in millionths of a microsecond, so that small steps are not
 * lost by rounding. */

#include "servo.h"

#include "board_pins.h"
#include "driver/ledc.h"
#include "esp_err.h"

#define SERVO_FREQ_HZ     50
#define SERVO_PERIOD_US   (1000000 / SERVO_FREQ_HZ)
#define SERVO_BITS        LEDC_TIMER_14_BIT
#define SERVO_TIMER       LEDC_TIMER_0
#define SERVO_CHANNEL     LEDC_CHANNEL_0

static int64_t position_pus;    /* pulse width in us * 1e6 */
static uint32_t current_duty;

static uint32_t to_duty(int64_t pus)
{
    return (uint32_t)((pus << SERVO_BITS) / SERVO_PERIOD_US / 1000000);
}

/* The servo jumps to this position at full speed, its real position after
 * power-on is not known */
void servo_init(int pulse_us)
{
    position_pus = (int64_t)pulse_us * 1000000;
    current_duty = to_duty(position_pus);

    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = SERVO_BITS,
        .timer_num = SERVO_TIMER,
        .freq_hz = SERVO_FREQ_HZ,
        .clk_cfg = LEDC_USE_APB_CLK,    /* all LEDC timers share one clock source */
    };
    const ledc_channel_config_t channel = {
        .gpio_num = PIN_SERVO_PWM,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = SERVO_CHANNEL,
        .timer_sel = SERVO_TIMER,
        .duty = current_duty,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void servo_move(int target_us, int speed_us_per_s, uint32_t dt_us)
{
    const int64_t target = (int64_t)target_us * 1000000;
    const int64_t step = (int64_t)speed_us_per_s * dt_us;

    if (position_pus < target) {
        position_pus = position_pus + step < target ? position_pus + step : target;
    } else {
        position_pus = position_pus - step > target ? position_pus - step : target;
    }

    const uint32_t duty = to_duty(position_pus);
    if (duty != current_duty) {
        current_duty = duty;
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CHANNEL, duty));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CHANNEL));
    }
}

int servo_get_us(void)
{
    return (int)(position_pus / 1000000);
}
