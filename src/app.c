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

static bool
parse_bool(const char *s, bool fallback)
{
	if (!strcasecmp(s, "yes") || !strcasecmp(s, "true") || !strcasecmp(s, "1"))
		return true;
	if (!strcasecmp(s, "no") || !strcasecmp(s, "false") || !strcasecmp(s, "0"))
		return false;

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

/*
 * Substitutes text and refuses to hand back anything with a macro still
 * in it. Two ways one survives: the template named a variable no selected
 * module defines (caught by the missing out-param), or a module *value*
 * referenced a variable defined later, which merge_expanded deliberately
 * leaves literal and which would then be copied through verbatim (caught
 * by the second scan).
 */
static char *
substitute_strict(const char *text, const KV *vars, const char *app,
                  const char *what)
{
	char *missing = nullptr;
	char *out = template_substitute_check(text, vars, &missing);
	char *leftover;

	if (missing)
		die("%s: %s references @%s@, which no selected module defines; "
		    "nothing was changed", app, what, missing);

	leftover = template_find_macro(out);
	if (leftover)
		die("%s: %s still contains @%s@ after substitution (a module value "
		    "references a variable defined later); nothing was changed",
		    app, what, leftover);

	return out;
}

[[nodiscard]] static int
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
	AppFile *cur = nullptr;

	text = read_file(path);
	if (!text)
		return nullptr;

	a = ecalloc(1, sizeof(App));
	a->name = estrdup(name);
	a->enabled = true;

	copy = estrdup(text);
	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(nullptr, "\n", &saveptr)) {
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
		} else if (strcmp(key, "requires") == 0) {
			for (size_t i = 0; i < a->nrequires; i++)
				free(a->requires[i]);
			free(a->requires);
			a->requires = split_words(val, &a->nrequires);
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
	for (i = 0; i < a->nrequires; i++)
		free(a->requires[i]);
	free(a->requires);
	for (i = 0; i < a->nfiles; i++) {
		free(a->files[i].tmpl);
		free(a->files[i].target);
	}
	free(a->files);
	free(a);
}

static bool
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

bool
app_installed(const App *a)
{
	for (size_t i = 0; i < a->nrequires; i++) {
		const char *req = a->requires[i];
		bool found;

		if (strchr(req, '/')) {
			char *path = expand_home(req);

			found = access(path, F_OK) == 0;
			free(path);
		} else {
			found = in_path(req);
		}

		if (!found) {
			vinfo("%s: %s not found, skipping", a->name, req);
			return false;
		}
	}

	return true;
}

void
rendered_free(Rendered *r)
{
	size_t i;

	if (!r)
		return;

	free(r->name);
	free(r->reload);
	for (i = 0; i < r->nfiles; i++) {
		free(r->files[i].target);
		free(r->files[i].content);
	}
	free(r->files);
	free(r);
}

Rendered *
app_render(const App *a, const KV *vars, const char *config_root)
{
	Rendered *r;
	size_t i;

	if (!a->enabled) {
		vinfo("%s: disabled, skipping", a->name);
		return nullptr;
	}

	r = ecalloc(1, sizeof(Rendered));
	r->name = estrdup(a->name);
	if (a->nfiles)
		r->files = ecalloc(a->nfiles, sizeof(*r->files));

	for (i = 0; i < a->nfiles; i++) {
		char *tmpl_path, *target_path;
		char resolved_tmpl[TS_PATH_MAX];
		char *content;

		if (!a->files[i].tmpl || !a->files[i].target) {
			warn("%s: file entry #%zu missing template/target, skipping",
			     a->name, i + 1);
			continue;
		}

		tmpl_path = substitute_strict(a->files[i].tmpl, vars, a->name,
		                              "template path");
		target_path = substitute_strict(a->files[i].target, vars, a->name,
		                                "target path");

		if (tmpl_path[0] == '/' || tmpl_path[0] == '~') {
			char *tmpl_expanded = expand_home(tmpl_path);

			pathf(resolved_tmpl, sizeof(resolved_tmpl), "%s", tmpl_expanded);
			free(tmpl_expanded);
		} else {
			pathf(resolved_tmpl, sizeof(resolved_tmpl), "%s/%s",
			      config_root, tmpl_path);
		}

		content = read_file(resolved_tmpl);
		if (!content) {
			warn("%s: could not read template %s", a->name, resolved_tmpl);
			free(tmpl_path);
			free(target_path);
			continue;
		}

		r->files[r->nfiles].target = expand_home(target_path);
		r->files[r->nfiles].content =
		    substitute_strict(content, vars, a->name, resolved_tmpl);
		r->nfiles++;

		free(content);
		free(tmpl_path);
		free(target_path);
	}

	if (a->reload && *a->reload)
		r->reload = substitute_strict(a->reload, vars, a->name,
		                              "reload command");

	return r;
}

static bool
same_content(const char *path, const char *content)
{
	char *current;
	bool same;

	if (access(path, F_OK) != 0)
		return false;
	if (!(current = read_file(path)))
		return false;

	same = strcmp(current, content) == 0;
	free(current);
	return same;
}

void
app_commit(const Rendered *r)
{
	bool changed = r->nfiles == 0;

	for (size_t i = 0; i < r->nfiles; i++) {
		const RenderedFile *f = &r->files[i];

		if (!force && same_content(f->target, f->content)) {
			vinfo("%s: %s unchanged", r->name, f->target);
			continue;
		}

		changed = true;
		if (write_file_atomic(f->target, f->content, strlen(f->content)) != 0)
			warn("%s: failed to write %s", r->name, f->target);
		else
			vinfo("%s: wrote %s", r->name, f->target);
	}

	if (!changed || !r->reload || !*r->reload)
		return;

	int rc = system(r->reload);

	if (rc != 0)
		warn("%s: reload command exited with status %d", r->name, rc);
}
