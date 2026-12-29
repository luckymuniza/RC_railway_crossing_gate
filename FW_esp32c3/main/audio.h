#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Loops the sound: the uploaded WAV if there is a valid one, else the built-in */

void audio_init(void);
void audio_start(void);         /* also cancels audio_finish() */
void audio_finish(void);        /* stop at the end of the current loop */
void audio_mute(bool mute);     /* keeps running, only silent */
bool audio_is_playing(void);
/* Position in the loop that is heard now, and loop length, in samples */
void audio_get_position(uint32_t *position, uint32_t *length);

/* Upload of a new WAV: begin, write all the data in order, end */
#define AUDIO_UPLOAD_BLOCK  4096
bool audio_upload_begin(size_t size);   /* false if playing or too big */
bool audio_upload_block(size_t offset, uint8_t *data, size_t size);
const char *audio_upload_end(void);     /* NULL if OK, else the reason */
bool audio_use_builtin(void);           /* false if playing */
bool audio_is_uploaded(void);
uint32_t audio_length_ms(void);
