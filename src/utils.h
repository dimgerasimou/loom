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

/*
 * The paths a path with "*" in its folders stands for, sorted; the part
 * after the last such folder doesn't have to exist. A path without "*"
 * stands for itself. Free with free_words().
 */
char **expand_path(const char *path, size_t *out_n);

/* Creates the parent directories of path. Returns 0, or -1 on error. */
[[nodiscard]] int ensure_parent_dirs(const char *path);

/* Writes data to path through a temporary file and rename(), so a reader
 * never sees half a file. Returns 0, or -1 (after warning) on error. */
[[nodiscard]] int write_file_atomic(const char *path, const char *data, size_t len);

bool is_dir(const char *path);
bool is_executable_file(const char *path);

/* True if cmd is an executable in $PATH. */
bool in_path(const char *cmd);

/*
 * Runs path and returns what it printed, newly allocated. Returns nullptr
 * (after warning) if it could not run or exited non-zero.
 */
[[nodiscard]] char *run_capture(const char *path);

/* Runs cmd with sh -c. Returns its exit status, after warning if it
 * isn't 0. */
int run_shell(const char *what, const char *cmd);

/* Runs cmd with sh -c and returns what it printed, newly allocated, or
 * nullptr (after warning) if it could not run or exited non-zero. */
[[nodiscard]] char *run_shell_capture(const char *what, const char *cmd);

/* Sorts an array of strings. */
void sort_words(char **words, size_t n);

/* Appends a copy of s to *words. */
void push_word(char ***words, size_t *n, size_t *cap, const char *s);

bool word_in(char *const *words, size_t n, const char *s);

/* Fills buf with $XDG_CONFIG_HOME/loom or $XDG_STATE_HOME/loom. */
void config_root_path(char *buf, size_t bufsz);
void state_dir_path(char *buf, size_t bufsz);

/*
 * snprintf() for paths. Not marked printf-like on purpose: GCC's
 * -Wformat-truncation fires on nearly every join of two path buffers.
 */
void pathf(char *buf, size_t bufsz, const char *fmt, ...);
