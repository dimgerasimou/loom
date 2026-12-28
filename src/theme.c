/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "buf.h"
#include "color.h"
#include "ini.h"
#include "template.h"
#include "theme.h"
#include "utils.h"

typedef struct {
	const char *name;
	double      dark;  /* how far from bg toward fg, or how much darker */
	double      light;
	bool        darken;
} Derived;

static const char *const required[] = {
	"bg", "fg", "red", "orange", "yellow", "green", "cyan", "blue", "purple",
	"pink", nullptr
};

/* Steps measured on Catppuccin Mocha and Latte. */
static const Derived derived[] = {
	{ "bg_dim",   0.20, 0.04, true  },
	{ "bg_dim2",  0.40, 0.08, true  },
	{ "surface0", 0.11, 0.21, false },
	{ "surface1", 0.22, 0.31, false },
	{ "surface2", 0.33, 0.41, false },
	{ "overlay0", 0.45, 0.51, false },
	{ "overlay1", 0.55, 0.61, false },
	{ "overlay2", 0.67, 0.71, false },
	{ "fg_dim2",  0.78, 0.80, false },
	{ "fg_dim",   0.89, 0.90, false },
};

static const char *const aliases[][2] = {
	{ "error", "red" }, { "warning", "yellow" }, { "success", "green" },
	{ "info", "blue" },
};

/* Terminal and editor roles: the colour each falls back to, dark and light. */
static const char *const roles[][3] = {
	{ "border",        "accent",   "accent"   },
	{ "cursor",        "fg",       "fg"       },
	{ "cursor_text",   "bg_dim2",  "bg"       },
	{ "mark1",         "accent2",  "accent2"  },
	{ "mark2",         "purple",   "purple"   },
	{ "mark3",         "cyan",     "cyan"     },
	{ "black",         "surface1", "fg_dim"   },
	{ "black_bright",  "surface2", "fg_dim2"  },
	{ "white",         "fg_dim2",  "surface2" },
	{ "white_bright",  "fg_dim",   "surface1" },
	{ "red_bright",    "red",      "red"      },
	{ "green_bright",  "green",    "green"    },
	{ "yellow_bright", "yellow",   "yellow"   },
	{ "blue_bright",   "blue",     "blue"     },
	{ "pink_bright",   "pink",     "pink"     },
	{ "cyan_bright",   "cyan",     "cyan"     },
};

/* Neither these nor any colour equal to one of the first ten (a theme's
 * own name for them, like Catppuccin's base) can be an accent. */
static const char *const not_accents[] = {
	"bg", "bg_dim", "bg_dim2", "fg", "fg_dim", "fg_dim2", "surface0",
	"surface1", "surface2", "overlay0", "overlay1", "overlay2", "accent",
	"accent2", "error", "warning", "success", "info", "border", "cursor",
	"cursor_text", "mark1", "mark2", "mark3", "black", "black_bright", "white",
	"white_bright", "red_bright", "green_bright", "yellow_bright", "blue_bright",
	"pink_bright", "cyan_bright", nullptr
};
static constexpr size_t NEUTRALS = 12;

static bool  listed(const char *const *list, const char *s);
static bool  neutral(const KV *palette, const char *key);
static char *theme_path(const char *config_root, const char *name, bool *generated);
static void  add_variant(Theme *t, const char *name, const KV *shared, const KV *own,
                         const char *path);
static Color must_color(const KV *kv, const char *key, const Theme *t, const Variant *v);
static void  derive(KV *kv, const Theme *t, const Variant *v);

static bool
listed(const char *const *list, const char *s)
{
	for (size_t i = 0; list[i]; i++)
		if (strcmp(list[i], s) == 0)
			return true;
	return false;
}

static bool
neutral(const KV *palette, const char *key)
{
	const char *val = kv_get(palette, key);

	if (listed(not_accents, key))
		return true;

	for (size_t i = 0; val && i < NEUTRALS; i++) {
		const char *n = kv_get(palette, not_accents[i]);

		if (n && strcasecmp(n, val) == 0)
			return true;
	}

	return false;
}

static char *
theme_path(const char *config_root, const char *name, bool *generated)
{
	char path[TS_PATH_MAX];

	if (!*name || strchr(name, '/'))
		return nullptr;

	pathf(path, sizeof(path), "%s/themes/%s.ini", config_root, name);
	if (access(path, R_OK) == 0) {
		*generated = false;
		return estrdup(path);
	}

	pathf(path, sizeof(path), "%s/themes/%s", config_root, name);
	if (is_executable_file(path)) {
		*generated = true;
		return estrdup(path);
	}

	return nullptr;
}

static void
add_variant(Theme *t, const char *name, const KV *shared, const KV *own,
            const char *path)
{
	Variant *v;
	const char *mode;

	t->variants = erealloc(t->variants, (t->nvariants + 1) * sizeof(*t->variants));
	v = &t->variants[t->nvariants++];
	v->name = estrdup(name);
	v->kv = kv_create();

	for (size_t i = 0; shared && i < shared->len; i++)
		if (strcmp(shared->items[i].key, "name") != 0)
			kv_set(v->kv, shared->items[i].key, shared->items[i].val);
	for (size_t i = 0; i < own->len; i++)
		kv_set(v->kv, own->items[i].key, own->items[i].val);

	mode = kv_get(v->kv, "mode");
	if (!mode) {
		mode = "dark";
	} else if (strcmp(mode, "dark") != 0 && strcmp(mode, "light") != 0) {
		warn("%s: [%s]: mode must be dark or light, not '%s'; using dark",
		     path, name, mode);
		mode = "dark";
	}
	v->mode = estrdup(mode);
}

char **
theme_list(const char *config_root, size_t *out_n)
{
	char dir[TS_PATH_MAX];
	char **names = nullptr;
	size_t n = 0, cap = 0;
	struct dirent *de;
	DIR *d;

	*out_n = 0;
	pathf(dir, sizeof(dir), "%s/themes", config_root);
	if (!(d = opendir(dir)))
		return nullptr;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX], name[TS_PATH_MAX];
		size_t len = strlen(de->d_name);

		if (de->d_name[0] == '.')
			continue;

		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (len > 4 && strcmp(de->d_name + len - 4, ".ini") == 0) {
			pathf(name, sizeof(name), "%.*s", (int)(len - 4), de->d_name);
		} else if (!strchr(de->d_name, '.') && is_executable_file(path)) {
			pathf(name, sizeof(name), "%s", de->d_name);
		} else {
			continue;
		}

		if (!word_in(names, n, name))
			push_word(&names, &n, &cap, name);
	}
	closedir(d);

	sort_words(names, n);
	*out_n = n;
	return names;
}

bool
theme_generated(const char *config_root, const char *name)
{
	bool generated = false;

	free(theme_path(config_root, name, &generated));
	return generated;
}

Theme *
theme_load(const char *config_root, const char *name)
{
	bool generated;
	char *path, *text;
	const char *display;
	KV *shared;
	Ini *ini;
	Theme *t;

	if (!(path = theme_path(config_root, name, &generated)))
		return nullptr;

	text = generated ? run_capture(path) : read_file(path);
	if (!text)
		die("theme '%s': %s %s; nothing was changed", name, path,
		    generated ? "failed" : "could not be read");

	ini = ini_parse(text, path);
	free(text);

	t = ecalloc(1, sizeof(Theme));
	t->name = estrdup(name);
	shared = ini_section(ini, "");
	display = shared ? kv_get(shared, "name") : nullptr;
	t->display = estrdup(display ? display : name);

	for (size_t i = 0; i < ini->len; i++)
		if (*ini->sections[i].name)
			add_variant(t, ini->sections[i].name, shared, ini->sections[i].kv, path);

	/* a theme with a single variant may skip the section header */
	if (!t->nvariants && shared)
		add_variant(t, name, nullptr, shared, path);

	ini_free(ini);

	if (!t->nvariants)
		die("theme '%s': %s has no colours", name, path);

	free(path);
	return t;
}

void
theme_free(Theme *t)
{
	if (!t)
		return;

	for (size_t i = 0; i < t->nvariants; i++) {
		free(t->variants[i].name);
		free(t->variants[i].mode);
		kv_free(t->variants[i].kv);
	}
	free(t->variants);
	free(t->name);
	free(t->display);
	free(t);
}

const Variant *
theme_variant(const Theme *t, const char *name)
{
	for (size_t i = 0; name && i < t->nvariants; i++)
		if (strcmp(t->variants[i].name, name) == 0)
			return &t->variants[i];

	return nullptr;
}

bool
theme_has_mode(const Theme *t, const char *mode)
{
	for (size_t i = 0; i < t->nvariants; i++)
		if (strcmp(t->variants[i].mode, mode) == 0)
			return true;
	return false;
}

const Variant *
theme_pick(const Theme *t, const char *mode, const char *preferred)
{
	const Variant *v = theme_variant(t, preferred);

	if (v && strcmp(v->mode, mode) == 0)
		return v;

	for (size_t i = 0; i < t->nvariants; i++)
		if (strcmp(t->variants[i].mode, mode) == 0)
			return &t->variants[i];

	return &t->variants[0];
}

static Color
must_color(const KV *kv, const char *key, const Theme *t, const Variant *v)
{
	const char *val = kv_get(kv, key);
	Color c;

	if (!val)
		die("theme '%s' [%s]: '%s' is missing; nothing was changed",
		    t->name, v->name, key);
	if (!color_parse(val, &c))
		die("theme '%s' [%s]: '%s' is not a colour ('%s'); nothing was changed",
		    t->name, v->name, key, val);

	return c;
}

static void
derive(KV *kv, const Theme *t, const Variant *v)
{
	static const Color black = { 0, 0, 0, 1 };
	bool light = strcmp(v->mode, "light") == 0;
	Color bg, fg;

	for (size_t i = 0; required[i]; i++)
		(void)must_color(kv, required[i], t, v);

	bg = must_color(kv, "bg", t, v);
	fg = must_color(kv, "fg", t, v);

	for (size_t i = 0; i < sizeof(derived) / sizeof(derived[0]); i++) {
		const Derived *d = &derived[i];
		Color c = bg;
		char *hex;

		if (kv_get(kv, d->name))
			continue;

		color_mix(&c, d->darken ? &black : &fg, light ? d->light : d->dark);
		hex = color_hex(&c);
		kv_set(kv, d->name, hex);
		free(hex);
	}

	for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++)
		if (!kv_get(kv, aliases[i][0]))
			kv_set(kv, aliases[i][0], kv_get(kv, aliases[i][1]));
}

KV *
theme_palette(const Theme *t, const Variant *v, const char *accent)
{
	KV *kv = kv_create();
	bool light = strcmp(v->mode, "light") == 0;
	const char *val;
	Color c;

	for (size_t i = 0; i < v->kv->len; i++)
		if (strcmp(v->kv->items[i].key, "mode") != 0)
			kv_set(kv, v->kv->items[i].key, v->kv->items[i].val);

	template_resolve(kv);
	derive(kv, t, v);

	if (!accent || neutral(kv, accent) || !(val = kv_get(kv, accent)) ||
	    !color_parse(val, &c)) {
		if (accent && strcmp(accent, "blue") != 0)
			vinfo("theme '%s' [%s] has no colour '%s'; the accent is blue",
			      t->name, v->name, accent);
		val = kv_get(kv, "blue");
	}

	{
		char *copy = estrdup(val);

		kv_set(kv, "accent", copy);
		if (!kv_get(kv, "accent2"))
			kv_set(kv, "accent2", copy);
		free(copy);
	}

	for (size_t i = 0; i < sizeof(roles) / sizeof(roles[0]); i++)
		if (!kv_get(kv, roles[i][0]))
			kv_set(kv, roles[i][0], kv_get(kv, roles[i][light ? 2 : 1]));

	return kv;
}

char **
theme_accents(const KV *palette, size_t *out_n)
{
	char **names = nullptr;
	size_t n = 0, cap = 0;
	Color c;

	for (size_t i = 0; i < palette->len; i++)
		if (!neutral(palette, palette->items[i].key) &&
		    color_parse(palette->items[i].val, &c))
			push_word(&names, &n, &cap, palette->items[i].key);

	*out_n = n;
	return names;
}
