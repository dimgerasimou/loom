/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_BUF_H
#define THEME_SELECTOR_BUF_H

#include <stddef.h>

typedef struct {
	char  *data;
	size_t len;
	size_t cap;
} Buf;

void buf_init(Buf *b);
void buf_append(Buf *b, const char *s, size_t n);

/* Reads an open fd to EOF into a newly malloc'd, NUL-terminated string. */
char *slurp_fd(int fd);

/* Reads path's whole contents into a newly malloc'd, NUL-terminated
 * string. Returns NULL (after warning) if path can't be opened. */
char *read_file(const char *path);

#endif /* THEME_SELECTOR_BUF_H */
