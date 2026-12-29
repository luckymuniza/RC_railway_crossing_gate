/* Configuration over WiFi: access point, web server and the interface used by
 * index.html.
 *
 *   GET  /                    the page
 *   GET  /api/state           status and all settings as JSON
 *   POST /api/settings?a=1    change and save settings
 *   POST /api/action?do=...   close, open, jog, jog_end, save_up, save_down
 *   POST /api/sound           WAV file as the body
 *   POST /api/sound/builtin   forget the uploaded sound
 *
 * The handlers run in the web server task, so they take control_lock() before
 * they touch the gate or settings. Flash is written outside of the lock where
 * possible, to keep the gate running. */

#include "web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "control.h"
#include "crossing.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "gate.h"
#include "sensors.h"
#include "servo.h"
#include "settings.h"

/* WiFi password of the access point, at least 8 characters */
#define AP_PASSWORD  "railway123"
#define AP_CHANNEL   1

static const char *TAG = "web";

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[]   asm("_binary_index_html_end");

static httpd_handle_t server;

static esp_err_t send_error(httpd_req_t *req, const char *status, const char *text)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, text);
}

static esp_err_t page_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start);
}

/* The page asks for this once per second */
static esp_err_t state_handler(httpd_req_t *req)
{
    char json[768];
    size_t n = 0;

    control_lock();
    n += snprintf(json + n, sizeof(json) - n,
                  "{\"gate\":\"%s\",\"logic\":\"%s\",\"servo\":%d,"
                  "\"sensors\":[%d,%d,%d,%d],\"uploaded\":%d,\"sound_ms\":%u,\"settings\":{",
                  gate_state_name(), crossing_state_name(), servo_get_us(),
                  sensor_active(SENSOR_START), sensor_active(SENSOR_STOP),
                  sensor_active(SENSOR_START_2), sensor_active(SENSOR_STOP_2),
                  audio_is_uploaded(), (unsigned)audio_length_ms());
    for (size_t i = 0; i < settings_count() && n < sizeof(json); i++) {
        n += snprintf(json + n, sizeof(json) - n, "%s\"%s\":%d",
                      i ? "," : "", settings_name(i), (int)settings_get(i));
    }
    control_unlock();
    if (n < sizeof(json)) {
        n += snprintf(json + n, sizeof(json) - n, "}}");
    }
    if (n >= sizeof(json)) {
        return send_error(req, "500 Internal Server Error", "state is too long");
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, n);
}

static bool read_query(httpd_req_t *req, char *query, size_t size)
{
    return httpd_req_get_url_query_str(req, query, size) == ESP_OK;
}

/* Reads a whole number from the URL, false if missing or wrong */
static bool query_int(const char *query, const char *key, int32_t *value)
{
    char text[12];
    char *end;

    if (httpd_query_key_value(query, key, text, sizeof(text)) != ESP_OK) {
        return false;
    }
    *value = strtol(text, &end, 10);
    return end != text && *end == '\0';
}

/* POST /api/settings?name=value&... */
static esp_err_t settings_handler(httpd_req_t *req)
{
    char query[512];
    const char *bad = NULL;

    if (!read_query(req, query, sizeof(query))) {
        return send_error(req, "400 Bad Request", "no settings");
    }
    control_lock();
    const settings_t old = g_settings;
    for (size_t i = 0; i < settings_count() && !bad; i++) {
        char text[2];
        int32_t value;
        if (httpd_query_key_value(query, settings_name(i), text, sizeof(text)) == ESP_ERR_NOT_FOUND) {
            continue;
        }
        if (!query_int(query, settings_name(i), &value) || !settings_set(i, value)) {
            bad = settings_name(i);
        }
    }
    if (bad) {
        g_settings = old;   /* all or nothing */
    }
    control_unlock();

    if (bad) {
        char text[48];
        snprintf(text, sizeof(text), "wrong value: %s", bad);
        return send_error(req, "400 Bad Request", text);
    }
    if (!settings_save()) {
        return send_error(req, "500 Internal Server Error", "saving to flash failed");
    }
    return httpd_resp_sendstr(req, "Saved");
}

/* POST /api/action?do=... */
static esp_err_t action_handler(httpd_req_t *req)
{
    char query[64];
    char action[16];
    int32_t delta = 0;
    bool ok = true;
    bool save = false;

    if (!read_query(req, query, sizeof(query)) ||
        httpd_query_key_value(query, "do", action, sizeof(action)) != ESP_OK) {
        return send_error(req, "400 Bad Request", "no action");
    }

    control_lock();
    if (!strcmp(action, "close")) {
        crossing_signal_start();
    } else if (!strcmp(action, "open")) {
        crossing_reset();
    } else if (!strcmp(action, "jog")) {
        ok = query_int(query, "delta", &delta) && abs((int)delta) <= 200 && gate_jog(delta);
    } else if (!strcmp(action, "jog_end")) {
        gate_jog_end();
    } else if (!strcmp(action, "save_up") || !strcmp(action, "save_down")) {
        ok = gate_is_open();
        if (ok) {
            gate_jog(0);    /* stay here, also when nothing was moved yet */
            if (!strcmp(action, "save_up")) {
                g_settings.servo_up_us = servo_get_us();
            } else {
                g_settings.servo_down_us = servo_get_us();
            }
            save = true;
        }
    } else {
        ok = false;
    }
    control_unlock();

    if (!ok) {
        return send_error(req, "409 Conflict", "not possible now, open the gate first");
    }
    if (save && !settings_save()) {
        return send_error(req, "500 Internal Server Error", "saving to flash failed");
    }
    return httpd_resp_sendstr(req, "OK");
}

/* POST /api/sound with the WAV file as the body */
static esp_err_t sound_handler(httpd_req_t *req)
{
    const size_t size = req->content_len;

    if (size < 44) {
        return send_error(req, "400 Bad Request", "not a WAV file");
    }
    uint8_t *block = malloc(AUDIO_UPLOAD_BLOCK);
    if (!block) {
        return send_error(req, "500 Internal Server Error", "out of memory");
    }

    control_lock();
    const bool started = audio_upload_begin(size);
    control_unlock();
    if (!started) {
        free(block);
        /* The body was not read, so the connection must be closed */
        send_error(req, "409 Conflict", "file is too big, or the gate is not open");
        return ESP_FAIL;
    }

    const char *error = NULL;
    for (size_t offset = 0; offset < size && !error; ) {
        const size_t want = size - offset < AUDIO_UPLOAD_BLOCK ? size - offset : AUDIO_UPLOAD_BLOCK;
        size_t have = 0;
        int timeouts = 0;
        while (have < want) {
            const int got = httpd_req_recv(req, (char *)block + have, want - have);
            if (got == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) {
                continue;
            }
            if (got <= 0) {
                free(block);
                ESP_LOGW(TAG, "upload interrupted");
                return ESP_FAIL;
            }
            have += got;
        }
        if (!audio_upload_block(offset, block, want)) {
            error = "flash write failed";
        }
        offset += want;
    }
    free(block);

    if (!error) {
        control_lock();
        error = audio_upload_end();
        control_unlock();
    }
    if (error) {
        /* Close the connection, a part of the body may be unread */
        send_error(req, "400 Bad Request", error);
        return ESP_FAIL;
    }
    return httpd_resp_sendstr(req, "Sound saved");
}

static esp_err_t sound_builtin_handler(httpd_req_t *req)
{
    control_lock();
    const bool ok = audio_use_builtin();
    control_unlock();
    return ok ? httpd_resp_sendstr(req, "OK")
              : send_error(req, "409 Conflict", "not possible now, open the gate first");
}

/* Prepares WiFi but does not switch it on */
void web_init(void)
{
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t ap = {
        .ap = {
            .password = AP_PASSWORD,
            .channel = AP_CHANNEL,
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    uint8_t mac[6];

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));

    /* Each gate has its own name */
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
    ap.ap.ssid_len = snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid),
                              "RailwayGate-%02X%02X", mac[4], mac[5]);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
}

void web_start(void)
{
    static const httpd_uri_t uris[] = {
        { .uri = "/",                  .method = HTTP_GET,  .handler = page_handler },
        { .uri = "/api/state",         .method = HTTP_GET,  .handler = state_handler },
        { .uri = "/api/settings",      .method = HTTP_POST, .handler = settings_handler },
        { .uri = "/api/action",        .method = HTTP_POST, .handler = action_handler },
        { .uri = "/api/sound",         .method = HTTP_POST, .handler = sound_handler },
        { .uri = "/api/sound/builtin", .method = HTTP_POST, .handler = sound_builtin_handler },
    };
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 6144;
    cfg.lru_purge_enable = true;

    if (server) {
        return;
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &uris[i]));
    }
    ESP_LOGI(TAG, "AP is on, open http://192.168.4.1");
}

void web_stop(void)
{
    if (!server) {
        return;
    }
    ESP_ERROR_CHECK(httpd_stop(server));
    server = NULL;
    ESP_ERROR_CHECK(esp_wifi_stop());

    control_lock();
    gate_jog_end();
    control_unlock();
    ESP_LOGI(TAG, "AP is off");
}

bool web_is_running(void)
{
    return server != NULL;
}
