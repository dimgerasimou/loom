/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "app.h"
#include "buf.h"
#include "template.h"
#include "utils.h"

static int
parse_bool(const char *s, int fallback)
{
	if (!strcasecmp(s, "yes") || !strcasecmp(s, "true") || !strcasecmp(s, "1"))
		return 1;
	if (!strcasecmp(s, "no") || !strcasecmp(s, "false") || !strcasecmp(s, "0"))
		return 0;

	warn("unrecognized boolean value '%s', ignoring", s);
	return fallback;
}

static char *
expand_home(const char *path)
{
	const char *home;
	char *out;
	size_t homelen, restlen;

	if (path[0] != '~' || (path[1] != '/' && path[1] != '\0'))
		return estrdup(path);

	home = getenv("HOME");
	if (!home || !*home)
		die("HOME is not set");

	homelen = strlen(home);
	restlen = strlen(path + 1);
	out = emalloc(homelen + restlen + 1);
	memcpy(out, home, homelen);
	memcpy(out + homelen, path + 1, restlen + 1);
	return out;
}

static int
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

App *
app_parse(const char *path, const char *name)
{
	char *text, *copy, *line, *saveptr;
	App *a;
	AppFile *cur = NULL;

	text = read_file(path);
	if (!text)
		return NULL;

	a = ecalloc(1, sizeof(App));
	a->name = estrdup(name);
	a->enabled = 1;

	copy = estrdup(text);
	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(NULL, "\n", &saveptr)) {
		char *key, *val, *eq;

		key = strtrim(line);
		if (!*key || *key == '#')
			continue;

		if (strcmp(key, "[file]") == 0) {
			if (a->nfiles == a->filecap) {
				a->filecap = a->filecap ? a->filecap * 2 : 4;
				a->files = erealloc(a->files, a->filecap * sizeof(*a->files));
			}
			cur = &a->files[a->nfiles++];
			memset(cur, 0, sizeof(*cur));
			continue;
		}

		eq = strchr(key, '=');
		if (!eq) {
			warn("app '%s': ignoring malformed line: %s", name, key);
			continue;
		}
		*eq = '\0';
		val = strtrim(eq + 1);
		key = strtrim(key);
		if (!*key)
			continue;

		if (strcmp(key, "enabled") == 0) {
			a->enabled = parse_bool(val, a->enabled);
		} else if (strcmp(key, "reload") == 0) {
			free(a->reload);
			a->reload = estrdup(val);
		} else if (cur && strcmp(key, "template") == 0) {
			free(cur->tmpl);
			cur->tmpl = estrdup(val);
		} else if (cur && strcmp(key, "target") == 0) {
			free(cur->target);
			cur->target = estrdup(val);
		} else {
			warn("app '%s': ignoring unknown key '%s'", name, key);
		}
	}
	free(copy);
	free(text);

	return a;
}

void
app_free(App *a)
{
	size_t i;

	if (!a)
		return;

	free(a->name);
	free(a->reload);
	for (i = 0; i < a->nfiles; i++) {
		free(a->files[i].tmpl);
		free(a->files[i].target);
	}
	free(a->files);
	free(a);
}

void
app_apply(const App *a, const KV *vars, const char *config_root)
{
	size_t i;

	if (!a->enabled) {
		vinfo("%s: disabled, skipping", a->name);
		return;
	}

	for (i = 0; i < a->nfiles; i++) {
		char *tmpl_path, *target_path, *target_expanded;
		char resolved_tmpl[TS_PATH_MAX];
		char *content, *rendered;

		if (!a->files[i].tmpl || !a->files[i].target) {
			warn("%s: file entry #%zu missing template/target, skipping",
			     a->name, i + 1);
			continue;
		}

		tmpl_path = template_substitute(a->files[i].tmpl, vars);
		target_path = template_substitute(a->files[i].target, vars);

		if (tmpl_path[0] == '/' || tmpl_path[0] == '~') {
			char *tmpl_expanded = expand_home(tmpl_path);

			pathf(resolved_tmpl, sizeof(resolved_tmpl), "%s", tmpl_expanded);
			free(tmpl_expanded);
		} else {
			pathf(resolved_tmpl, sizeof(resolved_tmpl), "%s/%s",
			      config_root, tmpl_path);
		}

		target_expanded = expand_home(target_path);

		content = read_file(resolved_tmpl);
		if (!content) {
			warn("%s: could not read template %s", a->name, resolved_tmpl);
			free(tmpl_path);
			free(target_path);
			free(target_expanded);
			continue;
		}

		rendered = template_substitute(content, vars);
		free(content);

		if (write_file_atomic(target_expanded, rendered, strlen(rendered)) != 0)
			warn("%s: failed to write %s", a->name, target_expanded);
		else
			vinfo("%s: wrote %s", a->name, target_expanded);

		free(rendered);
		free(tmpl_path);
		free(target_path);
		free(target_expanded);
	}

	if (a->reload && *a->reload) {
		char *cmd = template_substitute(a->reload, vars);
		int rc = system(cmd);

		if (rc != 0)
			warn("%s: reload command exited with status %d", a->name, rc);
		free(cmd);
	}
}
