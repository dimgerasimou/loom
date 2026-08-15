/* See LICENSE file for copyright and license details. */

#ifndef LOOM_WALLPAPER_H
#define LOOM_WALLPAPER_H

#include <stddef.h>

/* One selectable image: what the menu shows, and where it actually is. */
typedef struct {
	char *label;
	char *path;
} Wallpaper;

/*
 * Lists the images offered for `theme`, sorted by label.
 *
 * Wallpapers live in <config_root>/wallpapers/<theme>/, which is a plain
 * directory rather than a module: a module is a set of "KEY = value"
 * layers merged into every app's variables, and an image is neither a
 * variable nor per-app. Keying the directory by theme name is all the
 * association that's needed.
 *
 * A theme with no directory of its own - or an empty one - falls back to
 * every image under <config_root>/wallpapers, labelled "<theme>/<file>"
 * so the menu still shows where each came from. That's what makes a
 * generated palette like pywal work: it derives its colors from whatever
 * image it's given, so restricting it to a set of its own would be
 * backwards.
 *
 * theme may be NULL (no theme applied yet), which takes the same
 * fallback. Returns NULL with *out_n == 0 if there are no images at all.
 */
Wallpaper *wallpaper_list(const char *config_root, const char *theme,
                           size_t *out_n);
void       wallpaper_list_free(Wallpaper *list, size_t n);

/*
 * Copies src into the state directory as "wallpaper.<ext>" and points
 * "<state>/wallpaper" at it, so consumers (feh, a pywal palette, your
 * xinitrc) have one stable path that never changes with the image's
 * format. The copy is byte-for-byte - no format conversion, so no
 * ImageMagick dependency and no re-encoding a PNG into a lossy JPEG just
 * to satisfy a filename.
 *
 * Any previously installed wallpaper.* is removed. Dies if src isn't a
 * readable regular file or the copy fails; a wallpaper that couldn't be
 * installed must not leave a half-written one behind for the next theme
 * apply to pick up.
 */
void wallpaper_install(const char *src);

/* Fills buf with "<state>/wallpaper" - the stable path installed above. */
void wallpaper_path(char *buf, size_t bufsz);

#endif /* LOOM_WALLPAPER_H */
