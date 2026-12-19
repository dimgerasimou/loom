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
#include "template.h"
#include "theme.h"
#include "utils.h"

/* Merges src into dst, macro-expanding each src value against dst first -
 * so a value can reference (via "@NAME@") any variable already set by an
 * earlier-merged layer, or by an earlier line within src itself, since dst
 * picks up each src entry immediately after expanding it. A reference to a
 * variable defined later (in this file or a later-merged layer) is left
 * as literal "@NAME@" text, same as template_substitute's usual rule -
 * there's no multi-pass resolution. src itself is never modified, so it's
 * safe to call this more than once against the same src - which is what
 * lets a loaded layer be cached and re-merged per app. */
static void
merge_expanded(KV *dst, const KV *src)
{
	size_t i;

	for (i = 0; i < src->len; i++) {
		char *expanded = template_substitute(src->items[i].val, dst);

		kv_set(dst, src->items[i].key, expanded);
		free(expanded);
	}
}

/* Loads dir/file for this module once and remembers the result, so a
 * generated source runs exactly once per apply however many apps consume
 * it. A missing file is cached as NULL - an optional layer that
 * contributes nothing. A file that exists but fails to load is fatal:
 * carrying on would render every app against a variable set that is
 * silently missing whatever that source was supposed to provide. */
static KV *
module_source(ModuleRef *m, const char *file)
{
	char path[TS_PATH_MAX];
	KV *kv = nullptr;
	size_t i;

	for (i = 0; i < m->ncache; i++)
		if (strcmp(m->cache[i].file, file) == 0)
			return m->cache[i].kv;

	pathf(path, sizeof(path), "%s/%s", m->dir, file);

	if (access(path, F_OK) == 0) {
		kv = load_kv_source(path);
		if (!kv)
			die("module '%s = %s': %s failed; nothing was changed",
			    m->type, m->name, path);
	}

	if (m->ncache == m->cachecap) {
		m->cachecap = m->cachecap ? m->cachecap * 2 : 4;
		m->cache = erealloc(m->cache, m->cachecap * sizeof(*m->cache));
	}
	m->cache[m->ncache].file = estrdup(file);
	m->cache[m->ncache].kv = kv;
	m->ncache++;

	return kv;
}

static void
module_cache_clear(ModuleRef *m)
{
	size_t i;

	for (i = 0; i < m->ncache; i++) {
		free(m->cache[i].file);
		kv_free(m->cache[i].kv);
	}
	free(m->cache);
	m->cache = nullptr;
	m->ncache = 0;
	m->cachecap = 0;
}

/* Merges dir/file into dst if it exists; a missing optional layer is not
 * an error, it just contributes nothing. */
static void
merge_layer(KV *dst, ModuleRef *m, const char *file)
{
	KV *kv = module_source(m, file);

	if (kv)
		merge_expanded(dst, kv);
}

static bool
is_dir(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static char *
resolve_dir(const char *config_root, const char *type, const char *name)
{
	char path[TS_PATH_MAX];
	struct stat st;

	pathf(path, sizeof(path), "%s/modules/%s/%s", config_root, type, name);
	if (stat(path, &st) != 0)
		die("module '%s': preset '%s' not found (%s)", type, name, path);
	if (!S_ISDIR(st.st_mode))
		die("module '%s': preset '%s' must be a directory of per-app files (%s)",
		    type, name, path);

	return estrdup(path);
}

static ModuleRef *
find_module(Theme *t, const char *type)
{
	size_t i;

	for (i = 0; i < t->nmodules; i++)
		if (strcmp(t->modules[i].type, type) == 0)
			return &t->modules[i];

	return nullptr;
}

static void
set_module(Theme *t, const char *type, const char *name, char *dir)
{
	ModuleRef *m = find_module(t, type);

	if (m) {
		free(m->name);
		free(m->dir);
		module_cache_clear(m); /* the preset changed; its layers are stale */
		m->name = estrdup(name);
		m->dir = dir;
		return;
	}

	if (t->nmodules == t->modulecap) {
		t->modulecap = t->modulecap ? t->modulecap * 2 : 4;
		t->modules = erealloc(t->modules, t->modulecap * sizeof(*t->modules));
	}
	m = &t->modules[t->nmodules++];
	m->type = estrdup(type);
	m->name = estrdup(name);
	m->dir = dir;
	m->cache = nullptr;
	m->ncache = 0;
	m->cachecap = 0;
}

Theme *
theme_resolve(const char *config_root, const char *name)
{
	char path[TS_PATH_MAX];
	char *text, *copy, *line, *saveptr;
	KV *overrides;
	Theme *t;

	pathf(path, sizeof(path), "%s/themes/%s.conf", config_root, name);
	if (access(path, F_OK) != 0)
		return nullptr;

	text = read_file(path);
	if (!text)
		die("theme '%s': could not read %s", name, path);

	overrides = kv_create();
	t = ecalloc(1, sizeof(Theme));

	copy = estrdup(text);
	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(nullptr, "\n", &saveptr)) {
		char *eq, *key, *val;
		char typedir[TS_PATH_MAX];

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

		if (strcmp(key, "apps") == 0) {
			free(t->apps);
			t->apps = split_words(val, &t->napps);
			continue;
		}

		pathf(typedir, sizeof(typedir), "%s/modules/%s", config_root, key);
		if (is_dir(typedir))
			set_module(t, key, val, resolve_dir(config_root, key, val));
		else
			kv_set(overrides, key, val);
	}
	free(copy);
	free(text);

	t->overrides = overrides;

	return t;
}

void
theme_free(Theme *t)
{
	size_t i;

	if (!t)
		return;

	for (i = 0; i < t->nmodules; i++) {
		module_cache_clear(&t->modules[i]);
		free(t->modules[i].type);
		free(t->modules[i].name);
		free(t->modules[i].dir);
	}
	free(t->modules);
	kv_free(t->overrides);
	for (i = 0; i < t->napps; i++)
		free(t->apps[i]);
	free(t->apps);
	free(t);
}

void
theme_override_module(Theme *t, const char *config_root, const char *type,
                       const char *name)
{
	set_module(t, type, name, resolve_dir(config_root, type, name));
}

void
theme_preload(Theme *t, char *const *app_names, size_t napps)
{
	size_t i, j;

	for (i = 0; i < t->nmodules; i++) {
		(void)module_source(&t->modules[i], "common");
		for (j = 0; j < napps; j++)
			(void)module_source(&t->modules[i], app_names[j]);
	}
}

KV *
theme_vars_for_app(Theme *t, const char *app_name)
{
	KV *vars = kv_create();
	size_t i;

	for (i = 0; i < t->nmodules; i++) {
		merge_layer(vars, &t->modules[i], "common");
		merge_layer(vars, &t->modules[i], app_name);
	}
	merge_expanded(vars, t->overrides);

	return vars;
}

bool
theme_allows_app(const Theme *t, const char *app_name)
{
	size_t i;

	if (!t->apps)
		return true;

	for (i = 0; i < t->napps; i++)
		if (strcmp(t->apps[i], app_name) == 0)
			return true;

	return false;
}
