/* WiFi start and ESP-NOW. Messages are broadcast: every gate in range hears
 * them and link.c picks its own by the pair number. Broadcasts are not
 * confirmed, so link.c repeats them. */

#include "radio.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define QUEUE_LENGTH  8

typedef struct {
    uint8_t size;
    uint8_t data[RADIO_MAX_SIZE];
} packet_t;

static const uint8_t broadcast[ESP_NOW_ETH_ALEN] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static QueueHandle_t queue;

/* Runs in the WiFi task: only store the message for the control task */
static void on_receive(const esp_now_recv_info_t *info, const uint8_t *data, int size)
{
    packet_t packet;

    if (size <= 0 || size > RADIO_MAX_SIZE) {
        return;
    }
    packet.size = size;
    memcpy(packet.data, data, size);
    xQueueSend(queue, &packet, 0);
}

void radio_init(void)
{
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();

    queue = xQueueCreate(QUEUE_LENGTH, sizeof(packet_t));
    if (!queue) {
        abort();
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    /* Station mode without connecting anywhere is enough for ESP-NOW */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));     /* always listen */
    ESP_ERROR_CHECK(esp_wifi_set_channel(RADIO_CHANNEL, WIFI_SECOND_CHAN_NONE));

    esp_now_peer_info_t peer = {
        .channel = 0,           /* the current channel */
        .ifidx = WIFI_IF_STA,
    };
    memcpy(peer.peer_addr, broadcast, sizeof(broadcast));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_receive));
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
}

void radio_send(const void *data, size_t size)
{
    /* An error (for example a full buffer) is not important, link.c repeats */
    (void)esp_now_send(broadcast, data, size);
}

bool radio_receive(void *data, size_t size)
{
    packet_t packet;

    while (xQueueReceive(queue, &packet, 0) == pdTRUE) {
        if (packet.size == size) {
            memcpy(data, packet.data, size);
            return true;
        }
    }
    return false;
}
