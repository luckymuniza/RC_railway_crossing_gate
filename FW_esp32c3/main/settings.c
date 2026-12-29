/* Settings in RAM (g_settings) and their copy in flash (NVS).
 * The X macros build the defaults and the table from SETTINGS_LIST, so the
 * list in settings.h is the only place to edit. */

#include "settings.h"

#include "esp_err.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define NVS_NAMESPACE "gate"

static const char *TAG = "settings";

settings_t g_settings = {
#define X(name, min, max, def, shared) .name = def,
    SETTINGS_LIST(X)
#undef X
};

/* One row per setting: name, where the value is, allowed range */
static const struct {
    const char *name;
    int32_t *value;
    int32_t min;
    int32_t max;
    bool shared;
} table[] = {
#define X(name, min, max, def, shared) { #name, &g_settings.name, min, max, shared },
    SETTINGS_LIST(X)
#undef X
};

size_t settings_count(void)
{
    return sizeof(table) / sizeof(table[0]);
}

const char *settings_name(size_t index)
{
    return table[index].name;
}

int32_t settings_get(size_t index)
{
    return *table[index].value;
}

bool settings_is_shared(size_t index)
{
    return table[index].shared;
}

bool settings_set(size_t index, int32_t value)
{
    if (value < table[index].min || value > table[index].max) {
        return false;
    }
    *table[index].value = value;
    return true;
}

/* Values missing in flash keep their defaults, so the firmware can be
 * updated with new settings without losing the old ones */
void settings_load(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_flash_init();

    /* The NVS area is unusable (new layout): erase it and start with defaults */
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        ESP_LOGI(TAG, "nothing saved yet, using defaults");
        return;
    }
    for (size_t i = 0; i < settings_count(); i++) {
        int32_t value;
        if (nvs_get_i32(nvs, table[i].name, &value) == ESP_OK && !settings_set(i, value)) {
            ESP_LOGW(TAG, "%s = %d is out of range, using default", table[i].name, (int)value);
        }
    }
    nvs_close(nvs);
}

bool settings_save(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);

    if (err == ESP_OK) {
        for (size_t i = 0; i < settings_count() && err == ESP_OK; i++) {
            err = nvs_set_i32(nvs, table[i].name, *table[i].value);
        }
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "save failed: %s", esp_err_to_name(err));
    }
    return err == ESP_OK;
}
