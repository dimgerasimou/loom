/* See LICENSE file for copyright and license details. */

#ifndef LOOM_SOURCE_H
#define LOOM_SOURCE_H

#include "kv.h"

/*
 * Loads a palette or style file into a KV. If path is executable, it is run
 * and its stdout is parsed as "KEY = value" lines; otherwise path itself is
 * parsed directly. Either way the format is the same, so palettes and
 * styles - static or dynamically generated - are indistinguishable to
 * every caller past this point.
 *
 * Returns NULL (after warning) if path can't be read, the subprocess
 * couldn't be run, or - crucially - it ran but exited non-zero or was
 * killed. A generated source that failed is NOT the same as an empty one:
 * treating it as empty is how every "@NAME@" macro that depended on it
 * ends up written verbatim into a live config. Callers must treat NULL as
 * fatal for the whole apply rather than rendering a half-resolved theme.
 */
KV *load_kv_source(const char *path);

#endif /* LOOM_SOURCE_H */
