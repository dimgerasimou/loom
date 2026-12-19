/* See LICENSE file for copyright and license details. */

#pragma once

#include <linux/limits.h>
#include <stddef.h>

/* Room for paths joined from several PATH_MAX-sized parts. */
static constexpr size_t TS_PATH_MAX = PATH_MAX + 256;

extern bool verbose;
extern bool force;

void        set_name(const char *name);
const char *get_name(void);

/*
 * Prints a message to stderr and exits with 1.
 * If the format ends in ':', the error of errno follows.
 */
[[noreturn]] void die(const char *fmt, ...);

/* Like die(), without exiting. */
void warn(const char *fmt, ...);

/* Prints to stderr only with --verbose. */
void vinfo(const char *fmt, ...);

/* Prints a message and a pointer to --help, then exits with 1. */
[[noreturn]] void argerr(const char *fmt, ...);

/* Allocators that die instead of returning nullptr. */
void *ecalloc(size_t nmemb, size_t size);
void *emalloc(size_t size);
void *erealloc(void *ptr, size_t size);
char *estrdup(const char *s);

/* Trims whitespace in place; returns s past the leading whitespace. */
char *strtrim(char *s);

/* Splits s on spaces and tabs into a newly allocated array of words. */
char **split_words(const char *s, size_t *out_n);
void   free_words(char **words, size_t n);

/* Returns path with a leading "~/" replaced by $HOME, newly allocated. */
char *expand_home(const char *path);

/* Creates the parent directories of path. Returns 0, or -1 on error. */
[[nodiscard]] int ensure_parent_dirs(const char *path);

/* Fills buf with $XDG_CONFIG_HOME/loom or $XDG_STATE_HOME/loom. */
void config_root_path(char *buf, size_t bufsz);
void state_dir_path(char *buf, size_t bufsz);

/*
 * snprintf() for paths. Not marked printf-like on purpose: GCC's
 * -Wformat-truncation fires on nearly every join of two path buffers.
 */
void pathf(char *buf, size_t bufsz, const char *fmt, ...);
