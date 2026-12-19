/* See LICENSE file for copyright and license details. */

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "buf.h"
#include "utils.h"

static constexpr size_t BUF_INITIAL_CAP = 256;

void
buf_init(Buf *b)
{
	b->cap = BUF_INITIAL_CAP;
	b->len = 0;
	b->data = emalloc(b->cap);
}

void
buf_append(Buf *b, const char *s, size_t n)
{
	size_t newcap = b->cap;

	while (b->len + n + 1 > newcap)
		newcap *= 2;
	if (newcap != b->cap) {
		b->data = erealloc(b->data, newcap);
		b->cap = newcap;
	}

	memcpy(b->data + b->len, s, n);
	b->len += n;
}

char *
slurp_fd(int fd)
{
	Buf buf;
	char chunk[4096];
	ssize_t n;

	buf_init(&buf);
	while ((n = read(fd, chunk, sizeof(chunk))) > 0)
		buf_append(&buf, chunk, (size_t)n);
	buf_append(&buf, "\0", 1);

	return buf.data;
}

char *
read_file(const char *path)
{
	int fd;
	char *text;

	if ((fd = open(path, O_RDONLY)) < 0) {
		warn("open(%s):", path);
		return nullptr;
	}
	text = slurp_fd(fd);
	close(fd);
	return text;
}
