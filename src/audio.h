#ifndef DM_AUDIO_H
#define DM_AUDIO_H
#include <stdbool.h>
#include <stdint.h>
typedef enum {
    DM_AUDIO_IDLE=0, DM_AUDIO_PLAYING, DM_AUDIO_PAUSED,
    DM_AUDIO_EOF, DM_AUDIO_ERROR
} dm_audio_status;
enum { DM_AUDIO_CODEC_MP3=1, DM_AUDIO_CODEC_AAC=2, DM_AUDIO_CODEC_M4A=4 };
/* Call once on ARM9 after initializing SDK and filesystem. */
bool dm_audio_init(void);
/* Open and start a track, or enter DM_AUDIO_ERROR. Replaces old track. */
bool dm_audio_open(const char *path);
/* Must be called regularly from the foreground UI loop, never an IRQ. */
void dm_audio_tick(void);
void dm_audio_pause(bool paused);
void dm_audio_stop(void);
dm_audio_status dm_audio_state(void);
const char *dm_audio_error(void);
/* elapsed time in milliseconds (PCM queued/played approximation). */
uint32_t dm_audio_elapsed_ms(void);
uint32_t dm_audio_sample_rate(void);
uint8_t dm_audio_channels(void);
unsigned dm_audio_codecs(void);
void dm_audio_set_volume(unsigned percent);
unsigned dm_audio_volume(void);
/* Estimated duration for compressed tracks; 0 if unavailable. */
uint32_t dm_audio_duration_ms(void);
#endif
