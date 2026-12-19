/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

typedef struct {
	char *label; /* what the menu shows */
	char *path;
} Wallpaper;

/* <config>/wallpaper.conf. Every command may be nullptr. */
typedef struct {
	char *dir;    /* where images are picked from */
	char *set;    /* sets the wallpaper on every output */
	char *output; /* sets it on one output, for an output that appears */
} WallpaperConfig;

/* Reads <config>/wallpaper.conf. Without it, dir is <config>/wallpapers
 * and there are no commands. */
void wallpaper_config_load(const char *config_root, WallpaperConfig *wc);
void wallpaper_config_free(WallpaperConfig *wc);

/*
 * Lists the images in <dir>/<theme>, or, if there are none, every image in
 * dir and its subdirectories, labelled "<subdir>/<file>". Sorted by label.
 * theme may be nullptr.
 */
Wallpaper *wallpaper_list(const char *dir, const char *theme, size_t *out_n);
void       wallpaper_list_free(Wallpaper *list, size_t n);

/* Points <state>/wallpaper at image. Dies if image isn't a readable file. */
void wallpaper_install(const char *image);

/* Returns the image <state>/wallpaper points at, newly allocated, or
 * nullptr if none is set or it no longer exists. */
[[nodiscard]] char *wallpaper_current(void);

/*
 * Runs cmd with sh -c and $LOOM_WALLPAPER set to image, plus $LOOM_OUTPUT
 * set to output if it isn't nullptr. Returns its exit status.
 */
int wallpaper_run(const char *cmd, const char *image, const char *output);
