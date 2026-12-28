/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *name;
	char *mode; /* "dark" or "light" */
	KV   *kv;   /* the theme's shared keys, then the variant's own */
} Variant;

typedef struct {
	char    *name;    /* file name */
	char    *display; /* "name =" in the file, or name */
	Variant *variants; /* in file order */
	size_t   nvariants;
} Theme;

/* Returns the names of the themes in <config>/themes, sorted. */
char **theme_list(const char *config_root, size_t *out_n);

/* True if the theme is made by an executable, which takes a while to run. */
bool theme_generated(const char *config_root, const char *name);

/*
 * Reads <config>/themes/<name>.ini, or runs <config>/themes/<name> if that
 * is an executable, which must print the same format. Keys before the
 * first section are shared by every variant; each section is a variant.
 *
 * Returns nullptr if there is no such theme. Dies if it can't be read, a
 * generator fails, or it has no variants.
 */
Theme *theme_load(const char *config_root, const char *name);
void   theme_free(Theme *t);

/* Returns the variant called name, or nullptr. */
const Variant *theme_variant(const Theme *t, const char *name);

bool theme_has_mode(const Theme *t, const char *mode);

/*
 * Returns the variant to use for mode: preferred if it exists and has that
 * mode, else the first variant with that mode, else the first variant.
 * preferred may be nullptr.
 */
const Variant *theme_pick(const Theme *t, const char *mode, const char *preferred);

/*
 * Returns the colours of v, newly allocated: its own keys with every
 * reference resolved, then whatever it leaves out derived from bg and fg,
 * then accent set to the colour named accent (blue if v has no such
 * colour), then the terminal roles it leaves out. Dies if a required
 * colour is missing.
 */
KV *theme_palette(const Theme *t, const Variant *v, const char *accent);

/* Returns the names in palette that can be an accent, in palette order. */
char **theme_accents(const KV *palette, size_t *out_n);
