/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

typedef struct {
	char *label; /* what the menu shows */
	char *path;
} Wallpaper;

/*
 * Lists the images of the first of these folders that has any:
 * <dir>/<theme>/<mode>, <dir>/<theme>, <dir>/<mode>. Without any, lists
 * every image in dir and its subfolders, labelled "<subfolder>/<file>".
 * Sorted by label. theme and mode may be nullptr.
 */
Wallpaper *wallpaper_list(const char *dir, const char *theme, const char *mode,
                          size_t *out_n);
void       wallpaper_list_free(Wallpaper *list, size_t n);

/* Points <state>/wallpaper at image. Dies if image isn't a readable file. */
void wallpaper_install(const char *image);

/* Returns the image <state>/wallpaper points at, newly allocated, or
 * nullptr if none is set or it no longer exists. */
[[nodiscard]] char *wallpaper_current(void);

/* Returns the extension of path ("jpg" for a.b/c.jpg), or "" if it has
 * none or path is nullptr. Points into path. */
const char *wallpaper_ext(const char *path);

/*
 * Runs cmd with sh -c and $LOOM_WALLPAPER set to image, plus $LOOM_OUTPUT
 * set to output if it isn't nullptr. Returns its exit status.
 */
int wallpaper_run(const char *cmd, const char *image, const char *output);
