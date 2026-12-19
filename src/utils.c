/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <linux/limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "utils.h"

bool verbose = false;
bool force = false;

static const char *program_name;

void
set_name(const char *name)
{
	program_name = name;
}

const char *
get_name(void)
{
	return program_name;
}

void
die(const char *fmt, ...)
{
	va_list ap;
	int saved_errno = errno;

	fprintf(stderr, "%s: ", program_name);

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);

	if (fmt[0] && fmt[strlen(fmt) - 1] == ':')
		fprintf(stderr, " %s", strerror(saved_errno));
	fputc('\n', stderr);

	exit(1);
}

void
vinfo(const char *fmt, ...)
{
	va_list ap;

	if (!verbose)
		return;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

void
warn(const char *fmt, ...)
{
	va_list ap;
	int saved_errno = errno;

	fprintf(stderr, "%s: ", program_name);

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);

	if (fmt[0] && fmt[strlen(fmt) - 1] == ':')
		fprintf(stderr, " %s", strerror(saved_errno));
	fputc('\n', stderr);
}

void
argerr(const char *fmt, ...)
{
	va_list ap;

	fprintf(stderr, "%s: ", program_name);

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);

	fprintf(stderr, "\nTry '%s --help' for more information.\n", program_name);
	exit(1);
}

void *
ecalloc(const size_t nmemb, const size_t size)
{
	void *p;

	if ((p = calloc(nmemb, size)) == nullptr)
		die("calloc:");
	return p;
}

void *
emalloc(const size_t size)
{
	void *p;

	if ((p = malloc(size)) == nullptr)
		die("malloc:");
	return p;
}

void *
erealloc(void *ptr, size_t size)
{
	void *p;

	if ((p = realloc(ptr, size)) == nullptr)
		die("realloc:");
	return p;
}

char *
estrdup(const char *s)
{
	char *p;

	if ((p = strdup(s)) == nullptr)
		die("strdup:");
	return p;
}

char *
strtrim(char *s)
{
	char *end;

	while (isspace((unsigned char)*s))
		s++;
	if (!*s)
		return s;

	end = s + strlen(s) - 1;
	while (end > s && isspace((unsigned char)*end))
		*end-- = '\0';

	return s;
}

char **
split_words(const char *s, size_t *out_n)
{
	char *copy, *tok, *saveptr;
	char **words = nullptr;
	size_t n = 0, cap = 0;

	copy = estrdup(s);
	for (tok = strtok_r(copy, " \t", &saveptr); tok;
	     tok = strtok_r(nullptr, " \t", &saveptr)) {
		if (n == cap) {
			cap = cap ? cap * 2 : 4;
			words = erealloc(words, cap * sizeof(*words));
		}
		words[n++] = estrdup(tok);
	}
	free(copy);

	*out_n = n;
	return words;
}

/* Same incremental mkdir -p approach used across the other tools. */
int
ensure_parent_dirs(const char *path)
{
	char dir[TS_PATH_MAX];
	char *slash, *p;

	pathf(dir, sizeof(dir), "%s", path);
	slash = strrchr(dir, '/');
	if (!slash)
		return 0;
	*slash = '\0';
	if (!dir[0])
		return 0;

	for (p = dir + 1; *p; p++) {
		if (*p != '/')
			continue;

		*p = '\0';
		if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
			warn("mkdir(%s):", dir);
			return -1;
		}
		*p = '/';
	}

	if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
		warn("mkdir(%s):", dir);
		return -1;
	}

	return 0;
}

void
pathf(char *buf, size_t bufsz, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, bufsz, fmt, ap);
	va_end(ap);
}

void
config_root_path(char *buf, size_t bufsz)
{
	const char *xdg = getenv("XDG_CONFIG_HOME");
	const char *home = getenv("HOME");

	if (xdg && *xdg)
		pathf(buf, bufsz, "%s/loom", xdg);
	else if (home && *home)
		pathf(buf, bufsz, "%s/.config/loom", home);
	else
		die("\"HOME\" is not set");
}

void
state_dir_path(char *buf, size_t bufsz)
{
	const char *xdg = getenv("XDG_STATE_HOME");
	const char *home = getenv("HOME");

	if (xdg && *xdg)
		pathf(buf, bufsz, "%s/loom", xdg);
	else if (home && *home)
		pathf(buf, bufsz, "%s/.local/state/loom", home);
	else
		die("\"HOME\" is not set");
}
