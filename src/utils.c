/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "utils.h"

bool verbose = false;
bool force   = false;

static const char *program_name;

static void vmessage(const char *fmt, va_list ap, int saved_errno);
static void xdg_path(char *buf, size_t bufsz, const char *var, const char *fallback);

static void
vmessage(const char *fmt, va_list ap, int saved_errno)
{
	fprintf(stderr, "%s: ", program_name);
	vfprintf(stderr, fmt, ap);
	if (fmt[0] && fmt[strlen(fmt) - 1] == ':')
		fprintf(stderr, " %s", strerror(saved_errno));
	fputc('\n', stderr);
}

static void
xdg_path(char *buf, size_t bufsz, const char *var, const char *fallback)
{
	const char *xdg = getenv(var);
	const char *home = getenv("HOME");

	if (xdg && *xdg)
		pathf(buf, bufsz, "%s/loom", xdg);
	else if (home && *home)
		pathf(buf, bufsz, "%s/%s/loom", home, fallback);
	else
		die("\"HOME\" is not set");
}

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
	int saved_errno = errno;
	va_list ap;

	va_start(ap, fmt);
	vmessage(fmt, ap, saved_errno);
	va_end(ap);

	exit(1);
}

void
warn(const char *fmt, ...)
{
	int saved_errno = errno;
	va_list ap;

	va_start(ap, fmt);
	vmessage(fmt, ap, saved_errno);
	va_end(ap);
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
ecalloc(size_t nmemb, size_t size)
{
	void *p;

	if (!(p = calloc(nmemb, size)))
		die("calloc:");
	return p;
}

void *
emalloc(size_t size)
{
	void *p;

	if (!(p = malloc(size)))
		die("malloc:");
	return p;
}

void *
erealloc(void *ptr, size_t size)
{
	void *p;

	if (!(p = realloc(ptr, size)))
		die("realloc:");
	return p;
}

char *
estrdup(const char *s)
{
	char *p;

	if (!(p = strdup(s)))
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

void
free_words(char **words, size_t n)
{
	for (size_t i = 0; i < n; i++)
		free(words[i]);
	free(words);
}

char *
expand_home(const char *path)
{
	const char *home;
	char *out;
	size_t homelen, restlen;

	if (path[0] != '~' || (path[1] != '/' && path[1] != '\0'))
		return estrdup(path);

	home = getenv("HOME");
	if (!home || !*home)
		die("\"HOME\" is not set");

	homelen = strlen(home);
	restlen = strlen(path + 1);
	out = emalloc(homelen + restlen + 1);
	memcpy(out, home, homelen);
	memcpy(out + homelen, path + 1, restlen + 1);
	return out;
}

int
ensure_parent_dirs(const char *path)
{
	char dir[TS_PATH_MAX];
	char *slash;

	pathf(dir, sizeof(dir), "%s", path);
	slash = strrchr(dir, '/');
	if (!slash || slash == dir)
		return 0;
	*slash = '\0';

	for (char *p = dir + 1; ; p++) {
		bool last = *p == '\0';

		if (*p != '/' && !last)
			continue;

		*p = '\0';
		if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
			warn("mkdir(%s):", dir);
			return -1;
		}
		if (last)
			return 0;
		*p = '/';
	}
}

void
config_root_path(char *buf, size_t bufsz)
{
	xdg_path(buf, bufsz, "XDG_CONFIG_HOME", ".config");
}

void
state_dir_path(char *buf, size_t bufsz)
{
	xdg_path(buf, bufsz, "XDG_STATE_HOME", ".local/state");
}

void
pathf(char *buf, size_t bufsz, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, bufsz, fmt, ap);
	va_end(ap);
}
