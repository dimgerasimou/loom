/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "buf.h"
#include "source.h"
#include "utils.h"

/*
 * Runs path with its stdout on a pipe and returns everything it wrote, or
 * NULL if it failed. "Failed" includes exiting non-zero: a generated
 * palette that couldn't do its job must not be mistaken for one that
 * legitimately had nothing to say.
 */
static char *
run_capture(const char *path)
{
	int p[2];
	pid_t pid;
	int status;
	char *out;
	char *argv[2];

	if (pipe(p) < 0) {
		warn("pipe:");
		return nullptr;
	}

	pid = fork();
	if (pid < 0) {
		warn("fork:");
		close(p[0]);
		close(p[1]);
		return nullptr;
	}

	if (pid == 0) {
		argv[0] = (char *)path;
		argv[1] = nullptr;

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

static void
parse_kv_text(const char *text, KV *kv, const char *path)
{
	char *copy, *line, *saveptr;

	copy = estrdup(text);

	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(nullptr, "\n", &saveptr)) {
		char *eq, *key, *val;

		key = strtrim(line);
		if (!*key || *key == '#')
			continue;

		eq = strchr(key, '=');
		if (!eq) {
			warn("%s: ignoring malformed line: %s", path, key);
			continue;
		}

		*eq = '\0';
		val = eq + 1;
		key = strtrim(key);
		val = strtrim(val);

		if (!*key)
			continue;

		/* An empty value is almost always a generator that half
		 * worked (e.g. a shell source that failed, leaving its
		 * variables unset). It renders as an empty string, which
		 * for a color or font is just as unusable as a leftover
		 * macro - so say so loudly here. */
		if (!*val)
			warn("%s: '%s' has an empty value", path, key);

		kv_set(kv, key, val);
	}

	free(copy);
}

KV *
load_kv_source(const char *path)
{
	char *text;
	KV *kv;

	if (access(path, X_OK) == 0)
		text = run_capture(path);
	else
		text = read_file(path);

	if (!text)
		return nullptr;

	kv = kv_create();
	parse_kv_text(text, kv, path);
	free(text);

	return kv;
}
