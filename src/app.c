/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app.h"
#include "buf.h"
#include "ini.h"
#include "template.h"
#include "utils.h"

static constexpr char APP_INI[] = "app.ini";

static bool  parse_bool(const char *s, bool fallback, const char *app);
static bool  skipped_name(const char *name);
static void  collect(const char *dir, const char *rel, char ***out, size_t *n, size_t *cap);
static char *substitute_strict(const char *text, const KV *vars, const char *app,
                               const char *what);
static KV   *own_vars(const App *a, const KV *vars);
static bool  installed(const App *a, const char *dir);
static void  add_file(Rendered *r, const char *target, const char *content);
static bool  same_content(const char *path, const char *content);

static bool
parse_bool(const char *s, bool fallback, const char *app)
{
	if (!strcasecmp(s, "yes") || !strcasecmp(s, "true") || !strcasecmp(s, "1"))
		return true;
	if (!strcasecmp(s, "no") || !strcasecmp(s, "false") || !strcasecmp(s, "0"))
		return false;

	warn("app '%s': '%s' is not yes or no; ignoring it", app, s);
	return fallback;
}

/* Editor leftovers must never end up in a live config. */
static bool
skipped_name(const char *name)
{
	size_t len = strlen(name);

	return name[0] == '.' || name[len - 1] == '~' ||
	       (len > 4 && strcmp(name + len - 4, ".swp") == 0);
}

static void
collect(const char *dir, const char *rel, char ***out, size_t *n, size_t *cap)
{
	char path[TS_PATH_MAX];
	struct dirent *de;
	DIR *d;

	pathf(path, sizeof(path), "%s%s%s", dir, *rel ? "/" : "", rel);
	if (!(d = opendir(path)))
		return;

	while ((de = readdir(d))) {
		char sub[TS_PATH_MAX], full[TS_PATH_MAX];
		struct stat st;

		if (skipped_name(de->d_name))
			continue;
		if (!*rel && strcmp(de->d_name, APP_INI) == 0)
			continue;

		pathf(sub, sizeof(sub), "%s%s%s", rel, *rel ? "/" : "", de->d_name);
		pathf(full, sizeof(full), "%s/%s", dir, sub);
		if (stat(full, &st) != 0)
			continue;

		if (S_ISDIR(st.st_mode))
			collect(dir, sub, out, n, cap);
		else if (S_ISREG(st.st_mode))
			push_word(out, n, cap, sub);
	}
	closedir(d);
}

char **
app_list(const char *config_root, size_t *out_n)
{
	char dir[TS_PATH_MAX];
	char **names = nullptr;
	size_t n = 0, cap = 0;
	struct dirent *de;
	DIR *d;

	*out_n = 0;
	pathf(dir, sizeof(dir), "%s/apps", config_root);
	if (!(d = opendir(dir)))
		return nullptr;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX];

		if (de->d_name[0] == '.')
			continue;
		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (is_dir(path))
			push_word(&names, &n, &cap, de->d_name);
	}
	closedir(d);

	sort_words(names, n);
	*out_n = n;
	return names;
}

App *
app_load(const char *config_root, const char *name)
{
	char dir[TS_PATH_MAX], path[TS_PATH_MAX];
	char **rels = nullptr;
	size_t nrels = 0, cap = 0;
	const char *v;
	KV *files;
	Ini *ini;
	App *a;

	pathf(dir, sizeof(dir), "%s/apps/%s", config_root, name);
	if (!*name || strchr(name, '/') || !is_dir(dir))
		return nullptr;

	pathf(path, sizeof(path), "%s/%s", dir, APP_INI);
	ini = ini_load(path);

	a = ecalloc(1, sizeof(App));
	a->name = estrdup(name);
	a->enabled = true;

	for (size_t i = 0; i < ini->len; i++) {
		const char *sec = ini->sections[i].name;

		if (*sec && strcmp(sec, "files") != 0 && strcmp(sec, "vars") != 0)
			warn("%s: ignoring unknown section [%s]", path, sec);
	}

	if ((v = ini_get(ini, "", "enabled")))
		a->enabled = parse_bool(v, true, name);
	if ((v = ini_get(ini, "", "reload")) && *v)
		a->reload = estrdup(v);
	if ((v = ini_get(ini, "", "requires")))
		a->requires = split_words(v, &a->nrequires);
	if ((v = ini_get(ini, "", "dir")) && *v) {
		a->dir = estrdup(v);
	} else {
		pathf(path, sizeof(path), "~/.config/%s", name);
		a->dir = estrdup(path);
	}

	if (ini_section(ini, "")) {
		const KV *top = ini_section(ini, "");
		static const char *const known[] = { "enabled", "reload", "requires", "dir" };

		for (size_t i = 0; i < top->len; i++) {
			bool ok = false;

			for (size_t j = 0; j < sizeof(known) / sizeof(known[0]); j++)
				ok = ok || strcmp(top->items[i].key, known[j]) == 0;
			if (!ok)
				warn("app '%s': ignoring unknown key '%s'", name, top->items[i].key);
		}
	}

	collect(dir, "", &rels, &nrels, &cap);
	sort_words(rels, nrels);

	if (ini_section(ini, "vars"))
		a->vars = kv_copy(ini_section(ini, "vars"));

	files = ini_section(ini, "files");
	a->files = nrels ? ecalloc(nrels, sizeof(*a->files)) : nullptr;
	for (size_t i = 0; i < nrels; i++) {
		const char *target = files ? kv_get(files, rels[i]) : nullptr;

		pathf(path, sizeof(path), "%s/%s", dir, rels[i]);
		a->files[i].src = estrdup(path);
		if (target && *target) {
			a->files[i].target = estrdup(target);
		} else {
			pathf(path, sizeof(path), "%s/%s", a->dir, rels[i]);
			a->files[i].target = estrdup(path);
		}
	}
	a->nfiles = nrels;

	for (size_t i = 0; files && i < files->len; i++)
		if (!word_in(rels, nrels, files->items[i].key))
			warn("app '%s': [files] names '%s', which is not in %s",
			     name, files->items[i].key, dir);

	free_words(rels, nrels);
	ini_free(ini);

	return a;
}

void
app_free(App *a)
{
	if (!a)
		return;

	free(a->name);
	free(a->dir);
	free(a->reload);
	free_words(a->requires, a->nrequires);
	if (a->vars)
		kv_free(a->vars);
	for (size_t i = 0; i < a->nfiles; i++) {
		free(a->files[i].src);
		free(a->files[i].target);
	}
	free(a->files);
	free(a);
}

/* A macro can survive two ways: the template names a variable nobody
 * sets, or a variable refers to one that can't be resolved. */
static char *
substitute_strict(const char *text, const KV *vars, const char *app,
                  const char *what)
{
	char *missing = nullptr;
	char *out = template_substitute_check(text, vars, &missing);
	char *leftover;

	if (missing)
		die("%s: %s uses @%s@, which is not set; nothing was changed",
		    app, what, missing);

	if ((leftover = template_find_macro(out)))
		die("%s: %s still has @%s@ after substitution: a variable refers to "
		    "one that is not set, refers back to itself, or fails a filter; "
		    "nothing was changed", app, what, leftover);

	return out;
}

static KV *
own_vars(const App *a, const KV *vars)
{
	KV *own = kv_copy(vars);

	for (size_t i = 0; a->vars && i < a->vars->len; i++)
		kv_set(own, a->vars->items[i].key, a->vars->items[i].val);
	template_resolve(own);
	return own;
}

static bool
installed(const App *a, const char *dir)
{
	if (!a->nrequires) {
		size_t n;
		char **dirs = expand_path(dir, &n);
		bool found = false;

		for (size_t i = 0; i < n; i++)
			found = found || is_dir(dirs[i]);
		free_words(dirs, n);

		if (!found)
			vinfo("%s: %s doesn't exist, skipping", a->name, dir);
		return found;
	}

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

static void
add_file(Rendered *r, const char *target, const char *content)
{
	r->files = erealloc(r->files, (r->nfiles + 1) * sizeof(*r->files));
	r->files[r->nfiles].target = estrdup(target);
	r->files[r->nfiles].content = estrdup(content);
	r->nfiles++;
}

bool
app_installed(const App *a, const KV *loom_vars)
{
	KV *vars = own_vars(a, loom_vars);
	char *dir = substitute_strict(a->dir, vars, a->name, "dir");
	char *expanded = expand_home(dir);
	bool found = installed(a, expanded);

	free(expanded);
	free(dir);
	kv_free(vars);
	return found;
}

Rendered *
app_render(const App *a, const KV *loom_vars)
{
	Rendered *r;
	KV *vars;

	if (!a->enabled) {
		vinfo("%s: disabled, skipping", a->name);
		return nullptr;
	}

	if (!app_installed(a, loom_vars))
		return nullptr;

	vars = own_vars(a, loom_vars);
	r = ecalloc(1, sizeof(Rendered));
	r->name = estrdup(a->name);

	for (size_t i = 0; i < a->nfiles; i++) {
		char *raw, *content, *target, *path;
		char **paths;
		size_t npaths;

		if (!(raw = read_file(a->files[i].src)))
			die("%s: could not read %s; nothing was changed", a->name,
			    a->files[i].src);

		target = substitute_strict(a->files[i].target, vars, a->name, "a target");
		path = expand_home(target);
		content = substitute_strict(raw, vars, a->name, a->files[i].src);

		paths = expand_path(path, &npaths);
		if (!npaths)
			vinfo("%s: nothing matches %s, skipping", a->name, path);
		for (size_t j = 0; j < npaths; j++)
			add_file(r, paths[j], content);

		free_words(paths, npaths);
		free(content);
		free(path);
		free(target);
		free(raw);
	}

	if (a->reload)
		r->reload = substitute_strict(a->reload, vars, a->name, "reload");

	kv_free(vars);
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

bool
app_commit(const Rendered *r)
{
	bool changed = false;

	for (size_t i = 0; i < r->nfiles; i++) {
		const RenderedFile *f = &r->files[i];

		if (!force && same_content(f->target, f->content)) {
			vinfo("%s: %s unchanged", r->name, f->target);
			continue;
		}

		changed = true;
		if (write_file_atomic(f->target, f->content, strlen(f->content)) != 0)
			warn("%s: could not write %s", r->name, f->target);
		else
			vinfo("%s: wrote %s", r->name, f->target);
	}

	if (changed && r->reload)
		run_shell(r->name, r->reload);

	return changed;
}

void
rendered_free(Rendered *r)
{
	if (!r)
		return;

	free(r->name);
	free(r->reload);
	for (size_t i = 0; i < r->nfiles; i++) {
		free(r->files[i].target);
		free(r->files[i].content);
	}
	free(r->files);
	free(r);
}
