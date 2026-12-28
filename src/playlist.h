#ifndef DSIMEDIA_PLAYLIST_H
#define DSIMEDIA_PLAYLIST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DM_MAX_TRACKS 512
#define DM_MAX_FOLDERS 32
#define DM_PATH_MAX 512
#define DM_NAME_MAX 255

enum dm_codec { DM_MP3=1, DM_AAC=2, DM_M4A=4, DM_WAV=8 };
enum dm_repeat { DM_REPEAT_OFF, DM_REPEAT_ALL, DM_REPEAT_ONE };
enum dm_result { DM_OK=0, DM_EMPTY, DM_BAD_PATH, DM_IO, DM_NOMEM, DM_FULL };

typedef struct {
    char folder[DM_PATH_MAX];
    char (*names)[DM_NAME_MAX+1];
    uint16_t order[DM_MAX_TRACKS];
    unsigned count, position;
    bool shuffle, truncated;
    enum dm_repeat repeat;
    uint32_t rng;
} dm_playlist;

typedef struct {
    char path[DM_MAX_FOLDERS][DM_PATH_MAX];
    unsigned count;
} dm_folders;

// Playlist uses filenames (not whole paths) for bounded RAM. Caller initializes,
// then destroys. Scanning failure leaves an existing playlist untouched.
void dm_playlist_init(dm_playlist *p, uint32_t seed);
void dm_playlist_destroy(dm_playlist *p);
// Optional foreground callback for long folder scans. Nonzero cancels safely.
void dm_playlist_set_poll(int (*fn)(void *), void *ctx);
enum dm_result dm_playlist_scan(dm_playlist *p, const char *folder, unsigned codecs);
const char *dm_playlist_track(const dm_playlist *p);
bool dm_playlist_path(const dm_playlist *p, char *out, size_t capacity);
bool dm_playlist_select(dm_playlist *p, unsigned sorted_index);
void dm_playlist_shuffle(dm_playlist *p, bool enable);
bool dm_playlist_next(dm_playlist *p, bool natural_end);
bool dm_playlist_previous(dm_playlist *p);

// Saved folders are SD-only. Duplicate paths are not added. Paths are canonicalized
// (trailing slash removed, except volume root); no relative traversal.
bool dm_folders_add(dm_folders *f, const char *path);
bool dm_folders_remove(dm_folders *f, unsigned index);
enum dm_result dm_folders_load(dm_folders *f, const char *filename);
enum dm_result dm_folders_save(const dm_folders *f, const char *filename);
#endif
