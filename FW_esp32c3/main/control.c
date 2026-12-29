/* Control task: the heartbeat of the gate. Every 2 ms it reads the sensors,
 * runs the train logic, talks to the second gate and moves the gate one small step further.
 * No function called from here may wait; they only do a step and return. */

#include "control.h"

#include <stdlib.h>

#include "crossing.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "gate.h"
#include "link.h"
#include "sensors.h"

#define PERIOD_MS   2
/* Limit after a long pause (for example a flash write), so nothing jumps */
#define MAX_DT_US   50000

static SemaphoreHandle_t mutex;

void control_lock(void)
{
    xSemaphoreTake(mutex, portMAX_DELAY);
}

void control_unlock(void)
{
    xSemaphoreGive(mutex);
}

static void control_task(void *arg)
{
    int64_t last = esp_timer_get_time();

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(PERIOD_MS));

        /* Use the real elapsed time, the task may be delayed sometimes */
        const int64_t now = esp_timer_get_time();
        const uint32_t dt_us = now - last < MAX_DT_US ? now - last : MAX_DT_US;
        last = now;

        control_lock();
        /* The order matters: edges from sensors_update() are valid for one round */
        sensors_update(dt_us);
        crossing_update();
        link_update(dt_us);
        gate_update(dt_us);
        control_unlock();
    }
}

void control_start(void)
{
    link_init();
    mutex = xSemaphoreCreateMutex();
    if (!mutex || xTaskCreate(control_task, "control", 4096, NULL, 8, NULL) != pdPASS) {
        abort();
    }
}
