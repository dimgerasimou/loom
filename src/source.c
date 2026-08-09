/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "buf.h"
#include "source.h"
#include "utils.h"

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
		return NULL;
	}

	pid = fork();
	if (pid < 0) {
		warn("fork:");
		close(p[0]);
		close(p[1]);
		return NULL;
	}

	if (pid == 0) {
		argv[0] = (char *)path;
		argv[1] = NULL;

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
		warn("waitpid:");
	} else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		warn("%s exited with a non-zero status", path);
	}

	return out;
}

static void
parse_kv_text(const char *text, KV *kv)
{
	char *copy, *line, *saveptr;

	copy = estrdup(text);

	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(NULL, "\n", &saveptr)) {
		char *eq, *key, *val;

		key = strtrim(line);
		if (!*key || *key == '#')
			continue;

		eq = strchr(key, '=');
		if (!eq) {
			warn("ignoring malformed line: %s", key);
			continue;
		}

		*eq = '\0';
		val = eq + 1;
		key = strtrim(key);
		val = strtrim(val);

		if (!*key)
			continue;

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
		return NULL;

	kv = kv_create();
	parse_kv_text(text, kv);
	free(text);

	return kv;
}
