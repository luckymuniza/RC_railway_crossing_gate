/* Sound: WAV in flash -> CPU copies small blocks -> DMA -> I2S -> MAX98357A.
 *
 * The DMA of the ESP32-C3 cannot read flash, so the audio task copies blocks
 * of 240 samples (5.4 ms) to the DMA buffers and sleeps while they are full.
 * The file is mono, the I2S hardware sends each sample to both channels.
 *
 * There are two sounds: the built-in one (main/sound.wav, part of the firmware)
 * and the uploaded one in the flash partition "sound". */

#include "audio.h"

#include <string.h>

#include "board_pins.h"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "settings.h"

#define SAMPLE_RATE     44100
#define MIN_SAMPLES     (SAMPLE_RATE / 5)
#define MAX_SAMPLES     (SAMPLE_RATE * 2 + SAMPLE_RATE / 20)    /* 2 s and a small reserve */
#define DMA_BLOCKS      6
#define BLOCK_SAMPLES   240
#define LATENCY_SAMPLES (DMA_BLOCKS * BLOCK_SAMPLES)
#define GAIN_ONE        32768
#define GAIN_STEP       32      /* per sample: mute takes up to 23 ms, no clicks */

static const char *TAG = "audio";

extern const uint8_t builtin_start[] asm("_binary_sound_wav_start");
extern const uint8_t builtin_end[]   asm("_binary_sound_wav_end");

typedef struct {
    const uint8_t *data;    /* 16-bit mono samples in flash */
    uint32_t samples;
} sound_t;

static sound_t builtin;
static sound_t uploaded;
static bool uploaded_ok;

static const esp_partition_t *partition;
static const uint8_t *partition_data;
static uint8_t first_bytes[4];

static i2s_chan_handle_t tx;
static TaskHandle_t task;

/* Shared between the audio task and the callers */
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static sound_t sound;
static bool playing;
static bool finishing;
static bool muted;
static uint32_t pos;            /* next sample to send */
static uint32_t sent;           /* sent since start, saturates at LATENCY_SAMPLES */

/* WAV numbers are little-endian and may be at an odd address */
static uint32_t rd16(const uint8_t *p)
{
    return p[0] | (p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return rd16(p) | (rd16(p + 2) << 16);
}

/* Returns NULL if OK, else the reason */
static const char *wav_parse(const uint8_t *wav, size_t size, sound_t *out)
{
    bool have_format = false;

    if (size < 12 || memcmp(wav, "RIFF", 4) || memcmp(wav + 8, "WAVE", 4)) {
        return "not a WAV file";
    }
    for (size_t at = 12; at <= size && size - at >= 8; ) {
        const uint8_t *body = wav + at + 8;
        const size_t left = size - at - 8;
        const size_t length = rd32(wav + at + 4);

        if (length > left) {
            return "WAV file is damaged";
        }
        if (!memcmp(wav + at, "fmt ", 4) && length >= 16) {
            if (rd16(body) != 1 || rd16(body + 2) != 1 || rd16(body + 14) != 16 ||
                rd32(body + 4) != SAMPLE_RATE) {
                return "WAV must be 44100 Hz, 16-bit, mono, PCM";
            }
            have_format = true;
        } else if (!memcmp(wav + at, "data", 4)) {
            if (!have_format) {
                return "WAV file is damaged";
            }
            if (length / 2 < MIN_SAMPLES || length / 2 > MAX_SAMPLES) {
                return "sound must be 0.2 to 2 s long";
            }
            out->data = body;
            out->samples = length / 2;
            return NULL;
        }
        at += 8 + length + (length & 1);
    }
    return "no sound in the WAV file";
}

/* Fills one block. Returns false when the sound has ended. */
static bool fill_block(int16_t *block)
{
    static int32_t gain;
    bool running = true;

    memset(block, 0, BLOCK_SAMPLES * sizeof(*block));

    taskENTER_CRITICAL(&lock);
    const sound_t s = sound;
    uint32_t p = pos;
    const bool finish = finishing;
    const int32_t target = muted ? 0 : g_settings.volume_pct * GAIN_ONE / 100;
    taskEXIT_CRITICAL(&lock);

    /* The gain moves slowly to its target, so mute does not click */
    for (int i = 0; i < BLOCK_SAMPLES; i++) {
        if (gain < target) {
            gain = gain + GAIN_STEP < target ? gain + GAIN_STEP : target;
        } else {
            gain = gain - GAIN_STEP > target ? gain - GAIN_STEP : target;
        }
        block[i] = (int32_t)(int16_t)rd16(s.data + 2 * p) * gain / GAIN_ONE;
        if (++p == s.samples) {
            p = 0;
            if (finish) {
                running = false;
                break;
            }
        }
    }

    taskENTER_CRITICAL(&lock);
    pos = p;
    if (sent < LATENCY_SAMPLES) {
        sent += BLOCK_SAMPLES;
    }
    taskEXIT_CRITICAL(&lock);
    return running;
}

static void write_block(const int16_t *block)
{
    /* Sleeps while the DMA buffers are full */
    ESP_ERROR_CHECK(i2s_channel_write(tx, block, BLOCK_SAMPLES * sizeof(*block),
                                      NULL, portMAX_DELAY));
}

static void audio_task(void *arg)
{
    static int16_t block[BLOCK_SAMPLES];

    while (1) {
        if (!audio_is_playing()) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        gpio_set_level(PIN_AMP_SD_MODE, 1);

        const bool running = fill_block(block);
        write_block(block);
        if (running) {
            continue;
        }

        /* Let the DMA buffers play out */
        memset(block, 0, sizeof(block));
        for (int i = 0; i < DMA_BLOCKS; i++) {
            write_block(block);
        }
        taskENTER_CRITICAL(&lock);
        if (finishing) {        /* not restarted in the meantime */
            playing = false;
        }
        const bool stopped = !playing;
        taskEXIT_CRITICAL(&lock);
        if (stopped) {
            gpio_set_level(PIN_AMP_SD_MODE, 0);
        }
    }
}

/* Use the sound in the partition only if it is a valid WAV */
static void load_uploaded(void)
{
    uploaded_ok = partition_data &&
                  wav_parse(partition_data, partition->size, &uploaded) == NULL;
}

void audio_init(void)
{
    const gpio_config_t amplifier = {
        .pin_bit_mask = 1ULL << PIN_AMP_SD_MODE,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_set_level(PIN_AMP_SD_MODE, 0));
    ESP_ERROR_CHECK(gpio_config(&amplifier));

    const char *error = wav_parse(builtin_start, builtin_end - builtin_start, &builtin);
    if (error) {
        ESP_LOGE(TAG, "built-in sound: %s", error);
        abort();
    }
    sound = builtin;

    partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "sound");
    if (partition) {
        esp_partition_mmap_handle_t handle;
        const void *mapped;
        ESP_ERROR_CHECK(esp_partition_mmap(partition, 0, partition->size,
                                           ESP_PARTITION_MMAP_DATA, &mapped, &handle));
        partition_data = mapped;
    } else {
        ESP_LOGE(TAG, "no sound partition, upload will not work");
    }
    load_uploaded();
    ESP_LOGI(TAG, "%s sound, %u ms", uploaded_ok ? "uploaded" : "built-in",
             (unsigned)audio_length_ms());

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = DMA_BLOCKS;
    chan_cfg.dma_frame_num = BLOCK_SAMPLES;
    chan_cfg.auto_clear = true;     /* silence when there is no data */
    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        /* Mono: the hardware sends each sample to both left and right */
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_BCLK,
            .ws   = PIN_I2S_LRCLK,
            .dout = PIN_I2S_DIN,
            .din  = I2S_GPIO_UNUSED,
        },
    };
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &tx, NULL));
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));

    if (xTaskCreate(audio_task, "audio", 3072, NULL, 10, &task) != pdPASS) {
        abort();
    }
}

/* The sound is chosen here, so an upload never changes a running one */
void audio_start(void)
{
    taskENTER_CRITICAL(&lock);
    if (!playing) {
        sound = uploaded_ok ? uploaded : builtin;
        pos = 0;
        sent = 0;
        playing = true;
    }
    finishing = false;
    taskEXIT_CRITICAL(&lock);
    xTaskNotifyGive(task);
}

void audio_finish(void)
{
    taskENTER_CRITICAL(&lock);
    finishing = true;
    taskEXIT_CRITICAL(&lock);
}

void audio_mute(bool mute)
{
    muted = mute;
}

bool audio_is_playing(void)
{
    taskENTER_CRITICAL(&lock);
    const bool result = playing;
    taskEXIT_CRITICAL(&lock);
    return result;
}

void audio_get_position(uint32_t *position, uint32_t *length)
{
    taskENTER_CRITICAL(&lock);
    *length = sound.samples;
    /* Samples in the DMA buffers were not heard yet */
    *position = sent < LATENCY_SAMPLES
                ? 0 : (pos + sound.samples - LATENCY_SAMPLES) % sound.samples;
    taskEXIT_CRITICAL(&lock);
}

bool audio_upload_begin(size_t size)
{
    if (!partition_data || size > partition->size || audio_is_playing()) {
        return false;
    }
    uploaded_ok = false;    /* the built-in sound is used during the upload */
    return true;
}

bool audio_upload_block(size_t offset, uint8_t *data, size_t size)
{
    if (offset == 0) {
        /* Written last, so an interrupted upload is never taken as valid */
        memcpy(first_bytes, data, sizeof(first_bytes));
        memset(data, 0xFF, sizeof(first_bytes));
    }
    return esp_partition_erase_range(partition, offset, partition->erase_size) == ESP_OK &&
           esp_partition_write(partition, offset, data, size) == ESP_OK;
}

const char *audio_upload_end(void)
{
    if (esp_partition_write(partition, 0, first_bytes, sizeof(first_bytes)) != ESP_OK) {
        return "flash write failed";
    }
    const char *error = wav_parse(partition_data, partition->size, &uploaded);
    uploaded_ok = error == NULL;
    return error;
}

bool audio_use_builtin(void)
{
    if (!partition || audio_is_playing()) {
        return false;
    }
    uploaded_ok = false;
    return esp_partition_erase_range(partition, 0, partition->erase_size) == ESP_OK;
}

bool audio_is_uploaded(void)
{
    return uploaded_ok;
}

uint32_t audio_length_ms(void)
{
    return (uint64_t)(uploaded_ok ? uploaded.samples : builtin.samples) * 1000 / SAMPLE_RATE;
}
