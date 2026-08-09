/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_SOURCE_H
#define THEME_SELECTOR_SOURCE_H

#include "kv.h"

/*
 * Loads a palette or style file into a KV. If path is executable, it is run
 * and its stdout is parsed as "KEY = value" lines; otherwise path itself is
 * parsed directly. Either way the format is the same, so palettes and
 * styles - static or dynamically generated - are indistinguishable to
 * every caller past this point.
 *
 * Returns NULL (after warning) if path doesn't exist, can't be read, or
 * the subprocess couldn't be run.
 */
KV *load_kv_source(const char *path);

#endif /* THEME_SELECTOR_SOURCE_H */
