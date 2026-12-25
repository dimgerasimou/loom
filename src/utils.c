/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "buf.h"

#include "utils.h"

bool verbose = false;
bool force   = false;

static const char *program_name;

static void vmessage(const char *fmt, va_list ap, int saved_errno);
static void xdg_path(char *buf, size_t bufsz, const char *var, const char *fallback);
static int  cmp_str(const void *a, const void *b);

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

char **
expand_path(const char *path, size_t *out_n)
{
	const char *star = strrchr(path, '*');
	const char *rest;
	char pattern[TS_PATH_MAX];
	char **paths = nullptr;
	size_t n = 0, cap = 0;
	glob_t g;

	*out_n = 0;
	if (!star) {
		push_word(&paths, &n, &cap, path);
		*out_n = n;
		return paths;
	}

	rest = strchr(star, '/');
	if (!rest)
		rest = star + strlen(star);
	pathf(pattern, sizeof(pattern), "%.*s", (int)(rest - path), path);

	if (glob(pattern, 0, nullptr, &g) == 0) {
		for (size_t i = 0; i < g.gl_pathc; i++) {
			char full[TS_PATH_MAX];

			if (!is_dir(g.gl_pathv[i]))
				continue;
			pathf(full, sizeof(full), "%s%s", g.gl_pathv[i], rest);
			push_word(&paths, &n, &cap, full);
		}
		globfree(&g);
	}

	*out_n = n;
	return paths;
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

int
write_file_atomic(const char *path, const char *data, size_t len)
{
	char tmp[TS_PATH_MAX + 16];
	int fd;
	size_t off = 0;

	if (ensure_parent_dirs(path) < 0)
		return -1;

	pathf(tmp, sizeof(tmp), "%s.tmp.%d", path, (int)getpid());

	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		warn("open(%s):", tmp);
		return -1;
	}

	while (off < len) {
		ssize_t n = write(fd, data + off, len - off);

		if (n < 0) {
			warn("write(%s):", tmp);
			close(fd);
			unlink(tmp);
			return -1;
		}
		off += (size_t)n;
	}
	close(fd);

	if (rename(tmp, path) != 0) {
		warn("rename(%s, %s):", tmp, path);
		unlink(tmp);
		return -1;
	}

	return 0;
}

bool
is_dir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool
is_executable_file(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISREG(st.st_mode) && access(path, X_OK) == 0;
}

bool
in_path(const char *cmd)
{
	const char *path = getenv("PATH");
	char *copy, *dir, *saveptr;
	bool found = false;

	if (!path || !*path)
		return false;

	copy = estrdup(path);
	for (dir = strtok_r(copy, ":", &saveptr); dir && !found;
	     dir = strtok_r(nullptr, ":", &saveptr)) {
		char full[TS_PATH_MAX];

		pathf(full, sizeof(full), "%s/%s", dir, cmd);
		found = access(full, X_OK) == 0;
	}
	free(copy);

	return found;
}

char *
run_capture(const char *path)
{
	int p[2];
	pid_t pid;
	int status;
	char *out;

	if (pipe(p) < 0) {
		warn("pipe:");
		return nullptr;
	}

	if ((pid = fork()) < 0) {
		warn("fork:");
		close(p[0]);
		close(p[1]);
		return nullptr;
	}

	if (pid == 0) {
		char *argv[] = { (char *)path, nullptr };

		close(p[0]);
		if (dup2(p[1], STDOUT_FILENO) < 0)
			_exit(127);
		close(p[1]);
		execv(path, argv);
		_exit(127);
	}

	close(p[1]);
	out = slurp_fd(p[0]);
	close(p[0]);

	if (waitpid(pid, &status, 0) < 0) {
		warn("waitpid(%s):", path);
		free(out);
		return nullptr;
	}

	if (WIFSIGNALED(status)) {
		warn("%s was killed by signal %d", path, WTERMSIG(status));
		free(out);
		return nullptr;
	}

	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		warn("%s exited with status %d", path,
		     WIFEXITED(status) ? WEXITSTATUS(status) : -1);
		free(out);
		return nullptr;
	}

	return out;
}

int
run_shell(const char *what, const char *cmd)
{
	int rc = system(cmd);

	if (rc == -1)
		warn("%s: could not run '%s':", what, cmd);
	else if (WIFEXITED(rc) && WEXITSTATUS(rc) != 0)
		warn("%s: '%s' exited with status %d", what, cmd, WEXITSTATUS(rc));
	else if (!WIFEXITED(rc))
		warn("%s: '%s' did not exit normally", what, cmd);

	return rc;
}

char *
run_shell_capture(const char *what, const char *cmd)
{
	FILE *f = popen(cmd, "r");
	char *out;
	int rc;

	if (!f) {
		warn("%s: could not run '%s':", what, cmd);
		return nullptr;
	}

	out = slurp_fd(fileno(f));
	if ((rc = pclose(f)) != 0) {
		warn("%s: '%s' failed", what, cmd);
		free(out);
		return nullptr;
	}

	return out;
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

void
sort_words(char **words, size_t n)
{
	if (n > 1)
		qsort(words, n, sizeof(*words), cmp_str);
}

void
push_word(char ***words, size_t *n, size_t *cap, const char *s)
{
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 8;
		*words = erealloc(*words, *cap * sizeof(**words));
	}
	(*words)[(*n)++] = estrdup(s);
}

bool
word_in(char *const *words, size_t n, const char *s)
{
	for (size_t i = 0; i < n; i++)
		if (strcmp(words[i], s) == 0)
			return true;
	return false;
}
