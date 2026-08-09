/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "buf.h"
#include "source.h"
#include "theme.h"
#include "utils.h"

/* Merges dir/file into dst if it exists; a missing optional layer is not
 * an error, it just contributes nothing. */
static void
merge_layer(KV *dst, const char *dir, const char *file)
{
	char path[TS_PATH_MAX];
	KV *kv;

	pathf(path, sizeof(path), "%s/%s", dir, file);
	if (access(path, F_OK) != 0)
		return;

	kv = load_kv_source(path);
	if (!kv)
		return;

	kv_merge(dst, kv);
	kv_free(kv);
}

static char *
resolve_dir(const char *config_root, const char *kind, const char *name,
            const char *theme_name)
{
	char path[TS_PATH_MAX];
	struct stat st;

	pathf(path, sizeof(path), "%s/%ss/%s", config_root, kind, name);
	if (stat(path, &st) != 0)
		die("theme '%s': %s '%s' not found (%s)", theme_name, kind, name, path);
	if (!S_ISDIR(st.st_mode))
		die("theme '%s': %s '%s' must be a directory of per-app files (%s)",
		    theme_name, kind, name, path);

	return estrdup(path);
}

Theme *
theme_resolve(const char *config_root, const char *name)
{
	char path[TS_PATH_MAX];
	char *text, *copy, *line, *saveptr;
	char *palette_name = NULL, *style_name = NULL;
	KV *overrides;
	Theme *t;

	pathf(path, sizeof(path), "%s/themes/%s.conf", config_root, name);
	if (access(path, F_OK) != 0)
		return NULL;

	text = read_file(path);
	if (!text)
		die("theme '%s': could not read %s", name, path);

	overrides = kv_create();
	t = ecalloc(1, sizeof(Theme));

	copy = estrdup(text);
	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(NULL, "\n", &saveptr)) {
		char *eq, *key, *val;

		key = strtrim(line);
		if (!*key || *key == '#')
			continue;

		eq = strchr(key, '=');
		if (!eq) {
			warn("theme '%s': ignoring malformed line: %s", name, key);
			continue;
		}

		*eq = '\0';
		val = eq + 1;
		key = strtrim(key);
		val = strtrim(val);
		if (!*key)
			continue;

		if (strcmp(key, "palette") == 0) {
			free(palette_name);
			palette_name = estrdup(val);
		} else if (strcmp(key, "style") == 0) {
			free(style_name);
			style_name = estrdup(val);
		} else if (strcmp(key, "apps") == 0) {
			free(t->apps);
			t->apps = split_words(val, &t->napps);
		} else {
			kv_set(overrides, key, val);
		}
	}
	free(copy);
	free(text);

	if (!palette_name)
		die("theme '%s': missing 'palette ='", name);
	if (!style_name)
		die("theme '%s': missing 'style ='", name);

	t->style_dir = resolve_dir(config_root, "style", style_name, name);
	t->palette_dir = resolve_dir(config_root, "palette", palette_name, name);
	t->overrides = overrides;

	free(palette_name);
	free(style_name);

	return t;
}

void
theme_free(Theme *t)
{
	size_t i;

	if (!t)
		return;

	free(t->style_dir);
	free(t->palette_dir);
	kv_free(t->overrides);
	for (i = 0; i < t->napps; i++)
		free(t->apps[i]);
	free(t->apps);
	free(t);
}

KV *
theme_vars_for_app(const Theme *t, const char *app_name)
{
	KV *vars = kv_create();

	merge_layer(vars, t->style_dir, "common");
	merge_layer(vars, t->style_dir, app_name);
	merge_layer(vars, t->palette_dir, "common");
	merge_layer(vars, t->palette_dir, app_name);
	kv_merge(vars, t->overrides);

	return vars;
}

int
theme_allows_app(const Theme *t, const char *app_name)
{
	size_t i;

	if (!t->apps)
		return 1;

	for (i = 0; i < t->napps; i++)
		if (strcmp(t->apps[i], app_name) == 0)
			return 1;

	return 0;
}
