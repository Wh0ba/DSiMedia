#ifndef DM_M4A_DEMUX_H
#define DM_M4A_DEMUX_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef struct {
    FILE *file;
    uint32_t file_size, file_cursor, rate, channels, desc;
    uint32_t sizes_at, chunks_at, mapping_at;
    uint32_t fixed_size, sample_count, chunk_count, mapping_count;
    uint32_t chunk_index, sample_index, mapping_index, remaining, offset;
    uint32_t size_cache_start,size_cache_count;
    uint8_t size_cache[512];
    bool offsets64;
} dm_m4a;
/* Non-fragmented MP4 with a stereo/mono AAC-LC track (1024 samples per frame).
 * Tables read on demand, no allocations or trust of offsets from headers. */
bool dm_m4a_open(dm_m4a *m,FILE *f);
/* >0 compressed bytes; 0 end of track; -1 malformed/truncated/I/O. */
int dm_m4a_next(dm_m4a *m, uint8_t *output, size_t max);
#endif
