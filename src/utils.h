/* See LICENSE file for copyright and license details. */

#pragma once

#include <linux/limits.h>
#include <stddef.h>

/*
 * Used for every stack buffer that gets built by concatenating two or more
 * already-PATH_MAX-sized path fragments (config_root + "/apps/" + name,
 * etc). Plain PATH_MAX is too tight for that and trips -Wformat-truncation
 * since each fragment is conservatively assumed to be near-full-length.
 */
static constexpr size_t TS_PATH_MAX = PATH_MAX + 256;

extern bool verbose;
extern bool force;

void set_name(const char *name);
const char *get_name(void);

/*
 * Prints formated message to stderr and exits.
 * If last char is ':', prints strerror with set errno.
 */
[[noreturn]] void die(const char *fmt, ...);

/*
 * Prints formated message to stderr and returns.
 * If last char is ':', prints strerror with set errno.
 */
void warn(const char *fmt, ...);

/* Prints verbose info. */
void vinfo(const char *fmt, ...);

/* Prints formated message with prompt for '--help' */
[[noreturn]] void argerr(const char *fmt, ...);

void *ecalloc(const size_t nmemb, const size_t size);
void *emalloc(const size_t size);
void *erealloc(void *ptr, size_t size);
char *estrdup(const char *s);

/* Strips leading/trailing whitespace in place, returns s advanced past
 * any leading whitespace. */
char *strtrim(char *s);

/* Splits s on spaces/tabs into a newly malloc'd array of newly strdup'd
 * words; *out_n is set to the word count. Caller frees each word and the
 * array itself. */
char **split_words(const char *s, size_t *out_n);

/* mkdir -p the parent directory of path (path itself is not created). */
[[nodiscard]] int ensure_parent_dirs(const char *path);

/*
 * Fills buf with the config root (<XDG_CONFIG_HOME|~/.config>/loom) or
 * the state directory (<XDG_STATE_HOME|~/.local/state>/loom). Both die if
 * neither the XDG variable nor HOME is set. Shared rather than open-coded
 * so the wallpaper and the current-theme marker can't drift into
 * different directories.
 */
void config_root_path(char *buf, size_t bufsz);
void state_dir_path(char *buf, size_t bufsz);

/*
 * snprintf wrapper for building filesystem paths out of multiple
 * runtime-length fragments (config_root + "/apps/" + name, etc). Kept
 * deliberately unattributed as printf-like: GCC's -Wformat-truncation
 * flags any snprintf combining two fragments each conservatively assumed
 * to be near the destination's declared size, which fires on essentially
 * every multi-fragment path join regardless of the fragments' realistic
 * length. Still just vsnprintf underneath, still safe.
 */
void pathf(char *buf, size_t bufsz, const char *fmt, ...);

