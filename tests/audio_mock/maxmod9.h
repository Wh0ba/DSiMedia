#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef uint32_t mm_word;
typedef uint8_t mm_byte;
typedef void *mm_addr;
typedef enum {MM_STREAM_16BIT_STEREO} mm_stream_formats;
typedef mm_word (*mm_stream_func)(mm_word length,mm_addr dest,mm_stream_formats format);
typedef struct {unsigned sampling_rate,buffer_length;mm_stream_func callback;mm_stream_formats format;unsigned timer;bool manual;} mm_stream;
typedef struct {unsigned mod_count,samp_count;void *mem_bank;unsigned fifo_channel;} mm_ds_system;
#define MM_TIMER0 0
bool mmInit(mm_ds_system*);
void mmStreamOpen(mm_stream*);
void mmStreamClose(void);
void mmStreamUpdate(void);
mm_word mmStreamGetPosition(void);
void mmStreamVolume(mm_byte);
