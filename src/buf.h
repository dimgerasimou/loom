/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

typedef struct {
	char  *data;
	size_t len;
	size_t cap;
} Buf;

void buf_init(Buf *b);
void buf_append(Buf *b, const char *s, size_t n);

/* Reads fd to EOF into a newly allocated string. */
char *slurp_fd(int fd);

/* Reads a whole file into a newly allocated string. Returns nullptr
 * (after warning) if it can't be opened. */
[[nodiscard]] char *read_file(const char *path);

