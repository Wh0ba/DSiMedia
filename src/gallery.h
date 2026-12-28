#ifndef DSIMEDIA_GALLERY_H
#define DSIMEDIA_GALLERY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DM_GALLERY_NAME_MAX 255
#define DM_GALLERY_PATH_MAX 512

typedef struct {
    char name[DM_GALLERY_NAME_MAX+1];
    bool directory;
} dm_gallery_entry;

/* SD mounting is performed by frontend. Camera NAND mount (if available)
 * is attempted read-only here; initialization is idempotent. Returns true
 * if NAND camera partition was mounted; SD can still be browsed otherwise. */
bool dm_gallery_init(void);
bool dm_gallery_nand_available(void);
const char *dm_gallery_nand_root(void);
void dm_gallery_shutdown(void);
/* Optional foreground callback, return nonzero to cancel JPEG/directory/
 * PNG resize work; PNG inflate cannot be interrupted mid-call. */
void dm_gallery_set_poll(int (*fn)(void *), void *ctx);

/* Directory paths include a volume prefix, e.g. "sd:/".
 * Lists subfolders and supported image files, excluding dot entries.
 * Negative return is an error; if truncated, caller should show a notice. */
int dm_gallery_list(const char *dir, dm_gallery_entry *entries,
                    size_t capacity, bool *truncated);

/* Checked joins, disallowing slash and traversal in basename. */
bool dm_gallery_join(const char *dir, const char *name, char *out, size_t capacity);

/* Decode image to opaque RGB555 with bit 15 set; scale to fit and letterbox.
 * Destination must have width*height tightly packed uint16_t elements.
 * The function is synchronous, must not be called from IRQ/audio callback.
 * Returns false on unsupported/malformed/unreadable image. */
bool dm_gallery_read_image(const char *path, uint16_t *dst,
                           unsigned width, unsigned height);

#endif
