/* loom
 * Copyright (c) 2026 Dimitris Gerasimou
 * Licensed under the GNU General Public License v3.
 *
 * Themes the whole desktop from one place. A theme is a family of colour
 * variants, each dark or light; loom picks the variant for the current
 * mode, fills in the colours the theme leaves out, and renders every
 * app's templates with them. It knows nothing about any app: everything
 * is read from ~/.config/loom.
 *
 * An apply renders every template in memory first and writes nothing
 * until all of them succeeded, so a broken theme leaves every app as it
 * was. Only files that changed are written, and only their apps are
 * reloaded.
 *
 * It also picks wallpapers, remembers one per mode, and re-applies the
 * theme so a theme made from the wallpaper follows it.
 *
 * To understand everything, start reading main().
 */

#define _XOPEN_SOURCE 700

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "color.h"
#include "config.h"
#include "ini.h"
#include "kv.h"
#include "menu.h"
#include "template.h"
#include "theme.h"
#include "utils.h"
#include "wallpaper.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

static constexpr char DEFAULT_MENU[]   = "fuzzel --dmenu";
static constexpr char DEFAULT_MODE[]   = "dark";
static constexpr char DEFAULT_ACCENT[] = "blue";

typedef struct {
	Theme         *theme;
	const Variant *variant;
	KV            *palette;
	char          *accent; /* the accent in use, after any fallback */
} Selection;

static char config_root[TS_PATH_MAX];
static Ini *config;
static KV  *state;

static void        usage(void);
static const char *choice(const char *key);
static void        set_choice(const char *key, const char *val);
static const char *current_mode(void);
static const char *accent_for(const Theme *t, const Variant *v);
static const char *other_mode(const char *mode);
static bool        selection_load(Selection *s, const char *theme, const char *variant,
                                  bool required);
static bool        selection_load_mode(Selection *s, const char *mode, const char *theme,
                                       const char *variant, bool required);
static void        selection_free(Selection *s);
static KV         *build_vars(const Selection *s);
static void        add_command_vars(KV *vars);
static void        export_env(const Selection *s);
static App        *load_app(const char *name);
static void        apply(void);
static char       *pick(char *const *items, size_t n, const char *prompt);
static void        wallpaper_dir(char *buf, size_t bufsz);
static void        set_wallpaper(const char *image);
static void        change_mode(const char *mode);
static bool        theme_offers(const char *theme, const char *mode);
static bool        is_setter(const char *s);
static bool        cmd_theme(const char *name);
static bool        cmd_variant(const char *name);
static bool        cmd_mode(const char *mode);
static bool        cmd_accent(const char *name);
static bool        is_var_name(const char *s);
static void        cmd_set(char **args, int nargs);
static void        cmd_app(char **args, int nargs);
static void        cmd_choose(char **args, int nargs);
static void        cmd_wallpaper(char **args, int nargs);
static void        cmd_reset(void);
static void        cmd_get(char **args, int nargs);
static void        json_string(const char *s);
static void        cmd_status(char **args, int nargs);
static void        cmd_preview(char **args, int nargs);
static void        json_bool(const char *key, bool val);
static void        json_theme(const char *name, bool current);
static void        json_vars(void);
static void        json_apps(void);
static bool        list_json(const char *what);
static void        cmd_list(char **args, int nargs);

static void
usage(void)
{
	const char *n = get_name();

	printf("usage: %s [-f] [-v] [--config dir] [command]\n"
	       "\n"
	       "  theme [name]          pick a theme (a menu without a name)\n"
	       "  variant [name]        pick a variant; it becomes the default for its mode\n"
	       "  mode [dark|light|toggle]\n"
	       "                        switch between dark and light\n"
	       "  accent [name]         pick the accent of the current variant\n"
	       "  wallpaper [image]     pick or set a wallpaper, then re-apply\n"
	       "  wallpaper --output name\n"
	       "                        put the current wallpaper on output name\n"
	       "  wallpaper --current   print the current wallpaper\n"
	       "  apply                 render everything again with the current choices\n"
	       "  reset                 forget the choices and go back to config.ini\n"
       "  set [--all|--dark|--light] [name [value]]\n"
       "                        set a variable for the current mode, both or one;\n"
       "                        no value unsets it, no name lists them\n"
	       "  app name on|off       theme an app, or leave it as it is\n"
	       "  get name[|filters]    print one variable\n"
	       "  status [--json]       print the current choices\n"
	       "  preview [theme [variant]]\n"
	       "                        show a palette in the terminal\n"
	       "  list themes|variants|modes|accents|apps|wallpapers|vars\n"
	       "  list themes|accents|apps|wallpapers|vars --json\n"
	       "                        with their colours, files or values, for other programs\n"
	       "\n"
	       "theme, variant, mode and accent can be combined and apply once:\n"
	       "  %s mode light accent purple\n"
	       "\n"
	       "With no command, picks a theme.\n"
	       "\n"
	       "  -f, --force           write every file and run every reload, even if unchanged\n"
	       "  -v, --verbose         print what is written, skipped or unchanged\n"
	       "  --config dir          use dir instead of ~/.config/loom\n"
	       "  --version             print the version\n",
	       n, n);
}

/* A choice made with a command wins over config.ini until `loom reset`. */
static const char *
choice(const char *key)
{
	const char *v = kv_get(state, key);

	if (v && *v)
		return v;

	v = ini_get(config, "loom", key);
	return v && *v ? v : nullptr;
}

static void
set_choice(const char *key, const char *val)
{
	kv_set(state, key, val ? val : "");
}

static const char *
current_mode(void)
{
	const char *m = choice("mode");

	if (m && (strcmp(m, "dark") == 0 || strcmp(m, "light") == 0))
		return m;
	if (m)
		warn("mode must be dark or light, not '%s'; using %s", m, DEFAULT_MODE);

	return DEFAULT_MODE;
}

/* The accent chosen for v, else the one for every variant without its own. */
static const char *
accent_for(const Theme *t, const Variant *v)
{
	char key[256];
	const char *accent;

	pathf(key, sizeof(key), "accent.%s.%s", t->name, v->name);
	if (!(accent = choice(key)))
		accent = choice("accent");
	return accent ? accent : DEFAULT_ACCENT;
}

static const char *
other_mode(const char *mode)
{
	return strcmp(mode, "dark") == 0 ? "light" : "dark";
}

/* theme and variant may be nullptr for the current choices. Returns false
 * if no theme is chosen and required is false. */
static bool
selection_load(Selection *s, const char *theme, const char *variant, bool required)
{
	return selection_load_mode(s, current_mode(), theme, variant, required);
}

static bool
selection_load_mode(Selection *s, const char *mode, const char *theme,
                    const char *variant, bool required)
{
	const char *accent;
	char key[32];
	char **accents;
	size_t naccents;

	*s = (Selection){ 0 };

	if (!theme && !(theme = choice("theme"))) {
		if (!required)
			return false;
		die("no theme chosen; run `%s theme`", get_name());
	}

	/* a generated theme may print only the mode it is asked for */
	setenv("LOOM_MODE", mode, 1);

	if (!(s->theme = theme_load(config_root, theme)))
		die("unknown theme '%s'", theme);

	if (variant) {
		if (!(s->variant = theme_variant(s->theme, variant)))
			die("theme '%s' has no variant '%s'", theme, variant);
	} else {
		pathf(key, sizeof(key), "variant.%s", mode);
		s->variant = theme_pick(s->theme, mode, choice(key));
	}

	accent = accent_for(s->theme, s->variant);
	s->palette = theme_palette(s->theme, s->variant, accent);

	accents = theme_accents(s->palette, &naccents);
	s->accent = estrdup(word_in(accents, naccents, accent) ? accent : DEFAULT_ACCENT);
	free_words(accents, naccents);

	return true;
}

static void
selection_free(Selection *s)
{
	theme_free(s->theme);
	kv_free(s->palette);
	free(s->accent);
}

/* Later layers win: loom's own values, the palette, [vars], [vars.<mode>],
 * [vars.<theme>], [vars.<theme>.<mode>], then the values from `loom set`,
 * for both modes and then for this one. */
static KV *
build_vars(const Selection *s)
{
	char layers[4][TS_PATH_MAX], prefix[64];
	char *wallpaper = wallpaper_current();
	KV *vars = kv_create(), *kv;

	kv_set(vars, "mode", s->variant->mode);
	kv_set(vars, "theme", s->theme->name);
	kv_set(vars, "theme_name", s->theme->display);
	kv_set(vars, "variant", s->variant->name);
	kv_set(vars, "accent_name", s->accent);
	kv_set(vars, "wallpaper", wallpaper ? wallpaper : "");
	kv_set(vars, "wallpaper_ext", wallpaper_ext(wallpaper));
	free(wallpaper);

	for (size_t i = 0; i < s->palette->len; i++)
		kv_set(vars, s->palette->items[i].key, s->palette->items[i].val);

	pathf(layers[0], sizeof(layers[0]), "vars");
	pathf(layers[1], sizeof(layers[1]), "vars.%s", s->variant->mode);
	pathf(layers[2], sizeof(layers[2]), "vars.%s", s->theme->name);
	pathf(layers[3], sizeof(layers[3]), "vars.%s.%s", s->theme->name, s->variant->mode);
	for (size_t l = 0; l < 4; l++)
		if ((kv = ini_section(config, layers[l])))
			for (size_t i = 0; i < kv->len; i++)
				kv_set(vars, kv->items[i].key, kv->items[i].val);

	pathf(prefix, sizeof(prefix), "vars.%s.", s->variant->mode);
	for (size_t pass = 0; pass < 2; pass++) {
		for (size_t i = 0; i < state->len; i++) {
			const char *key = state->items[i].key, *val = state->items[i].val;

			if (!*val)
				continue;
			if (pass == 0 && strncmp(key, "vars.", 5) == 0 && !strchr(key + 5, '.'))
				kv_set(vars, key + 5, val);
			else if (pass == 1 && strncmp(key, prefix, strlen(prefix)) == 0)
				kv_set(vars, key + strlen(prefix), val);
		}
	}

	template_resolve(vars);
	return vars;
}

/* Runs [loom] vars and adds the "name = value" lines it prints. What is
 * already set wins, so a value can still be fixed in config.ini. */
static void
add_command_vars(KV *vars)
{
	const char *template = choice("vars");
	char *cmd, *out, *missing = nullptr;
	const KV *printed;
	Ini *ini;

	if (!template || !*template)
		return;

	cmd = template_substitute_check(template, vars, &missing);
	if (missing)
		die("[loom] vars uses @%s@, which is not set; nothing was changed", missing);
	if (!(out = run_shell_capture("vars", cmd)))
		die("[loom] vars failed; nothing was changed");

	ini = ini_parse(out, "[loom] vars");
	if ((printed = ini_section(ini, "")))
		for (size_t i = 0; i < printed->len; i++)
			if (!kv_get(vars, printed->items[i].key))
				kv_set(vars, printed->items[i].key, printed->items[i].val);
	template_resolve(vars);

	ini_free(ini);
	free(out);
	free(cmd);
}

/* For commands loom runs. */
static void
export_env(const Selection *s)
{
	char *wallpaper = wallpaper_current();

	setenv("LOOM_THEME", s->theme->name, 1);
	setenv("LOOM_VARIANT", s->variant->name, 1);
	setenv("LOOM_MODE", s->variant->mode, 1);
	setenv("LOOM_ACCENT", s->accent, 1);
	setenv("LOOM_WALLPAPER", wallpaper ? wallpaper : "", 1);
	free(wallpaper);
}

/* app_load, but `loom app` wins over "enabled =". */
static App *
load_app(const char *name)
{
	App *a = app_load(config_root, name);
	char key[256];
	const char *chosen;

	pathf(key, sizeof(key), "app.%s", name);
	if (a && (chosen = kv_get(state, key)) && *chosen)
		a->enabled = strcmp(chosen, "on") == 0;
	return a;
}

static void
apply(void)
{
	Selection s;
	Rendered **rendered;
	char **names;
	size_t napps, nrendered = 0;
	bool changed = false;
	const char *on_change;
	KV *vars;

	selection_load(&s, nullptr, nullptr, true);
	export_env(&s);
	vars = build_vars(&s);
	add_command_vars(vars);

	names = app_list(config_root, &napps);
	if (!napps)
		warn("no apps under %s/apps", config_root);

	rendered = napps ? emalloc(napps * sizeof(*rendered)) : nullptr;
	for (size_t i = 0; i < napps; i++) {
		App *a = load_app(names[i]);
		Rendered *r = a ? app_render(a, vars) : nullptr;

		if (r)
			rendered[nrendered++] = r;
		app_free(a);
	}

	/* everything rendered: nothing past here can fail the apply */
	state_save(state);

	for (size_t i = 0; i < nrendered; i++) {
		changed = app_commit(rendered[i]) || changed;
		rendered_free(rendered[i]);
	}

	if ((changed || force) && (on_change = choice("on_change")))
		run_shell("on_change", on_change);

	printf("%s %s, %s, accent %s%s\n", s.theme->name, s.variant->name,
	       s.variant->mode, s.accent, changed ? "" : " (nothing changed)");

	free(rendered);
	free_words(names, napps);
	kv_free(vars);
	selection_free(&s);
}

static char *
pick(char *const *items, size_t n, const char *prompt)
{
	const char *cmd = choice("menu");

	if (!n)
		die("nothing to pick from for %s", prompt);

	return menu_pick(cmd ? cmd : DEFAULT_MENU, items, n, prompt);
}

static void
wallpaper_dir(char *buf, size_t bufsz)
{
	const char *dir = ini_get(config, "wallpaper", "dir");
	char *expanded;

	if (!dir || !*dir) {
		pathf(buf, bufsz, "%s/wallpapers", config_root);
		return;
	}

	expanded = expand_home(dir);
	pathf(buf, bufsz, "%s", expanded);
	free(expanded);
}

/* Points the wallpaper at image, remembers it for the current mode and
 * runs [wallpaper] set. */
static void
set_wallpaper(const char *image)
{
	const char *set = ini_get(config, "wallpaper", "set");
	char key[32];
	char *current;

	wallpaper_install(image);
	if (!(current = wallpaper_current()))
		return;

	pathf(key, sizeof(key), "wallpaper.%s", current_mode());
	set_choice(key, current);
	setenv("LOOM_WALLPAPER", current, 1);

	if (set && *set)
		wallpaper_run(set, current, nullptr);
	free(current);
}

/* Brings back the wallpaper last used in mode, if there is one. */
static void
change_mode(const char *mode)
{
	const char *old = current_mode();
	char key[32];
	const char *saved;
	char *current;

	if (strcmp(old, mode) == 0)
		return;

	current = wallpaper_current();
	pathf(key, sizeof(key), "wallpaper.%s", old);
	if (current && !choice(key))
		set_choice(key, current);

	set_choice("mode", mode);

	pathf(key, sizeof(key), "wallpaper.%s", mode);
	saved = choice(key);
	if (saved && access(saved, R_OK) == 0 && (!current || strcmp(saved, current) != 0)) {
		char *copy = estrdup(saved);

		set_wallpaper(copy);
		free(copy);
	}
	free(current);
}

/* Loads theme as it would be in mode, since a generated theme may print
 * only that mode. */
static bool
theme_offers(const char *theme, const char *mode)
{
	const char *was = getenv("LOOM_MODE");
	char *saved = was ? estrdup(was) : nullptr;
	Theme *t;
	bool ok;

	setenv("LOOM_MODE", mode, 1);
	if (!(t = theme_load(config_root, theme)))
		die("unknown theme '%s'", theme);
	ok = theme_has_mode(t, mode);
	theme_free(t);

	if (saved)
		setenv("LOOM_MODE", saved, 1);
	else
		unsetenv("LOOM_MODE");
	free(saved);

	return ok;
}

static bool
is_setter(const char *s)
{
	return strcmp(s, "theme") == 0 || strcmp(s, "variant") == 0 ||
	       strcmp(s, "mode") == 0 || strcmp(s, "accent") == 0;
}

static bool
cmd_theme(const char *name)
{
	char **names;
	size_t n;
	char *picked = nullptr, *mode = nullptr;
	Theme *t;

	if (!name) {
		names = theme_list(config_root, &n);
		picked = pick(names, n, "theme ");
		free_words(names, n);
		if (!picked)
			return false;
		name = picked;
	}

	setenv("LOOM_MODE", current_mode(), 1);
	if (!(t = theme_load(config_root, name)))
		die("unknown theme '%s'", name);
	if (!theme_has_mode(t, current_mode()))
		mode = estrdup(t->variants[0].mode);
	theme_free(t);

	/* variants belong to the theme they came from */
	if (!choice("theme") || strcmp(choice("theme"), name) != 0) {
		set_choice("variant.dark", nullptr);
		set_choice("variant.light", nullptr);
	}
	set_choice("theme", name);
	if (mode)
		change_mode(mode);

	free(mode);
	free(picked);
	return true;
}

static bool
cmd_variant(const char *name)
{
	Selection s;
	const Variant *v;
	char *picked = nullptr;
	char key[32];

	selection_load(&s, nullptr, nullptr, true);

	if (!name) {
		char **names = emalloc(s.theme->nvariants * sizeof(*names));

		for (size_t i = 0; i < s.theme->nvariants; i++)
			names[i] = s.theme->variants[i].name;
		picked = pick(names, s.theme->nvariants, "variant ");
		free(names);
		if (!picked) {
			selection_free(&s);
			return false;
		}
		name = picked;
	}

	if (!(v = theme_variant(s.theme, name)))
		die("theme '%s' has no variant '%s'", s.theme->name, name);

	pathf(key, sizeof(key), "variant.%s", v->mode);
	set_choice(key, v->name);
	change_mode(v->mode);

	free(picked);
	selection_free(&s);
	return true;
}

static bool
cmd_mode(const char *mode)
{
	char *modes[] = { (char *)"dark", (char *)"light" };
	char *picked = nullptr;

	if (!mode) {
		if (!(picked = pick(modes, 2, "mode ")))
			return false;
		mode = picked;
	}

	if (strcmp(mode, "toggle") == 0)
		mode = other_mode(current_mode());
	else if (strcmp(mode, "dark") != 0 && strcmp(mode, "light") != 0)
		argerr("mode must be dark, light or toggle, not '%s'", mode);

	if (choice("theme") && !theme_offers(choice("theme"), mode))
		die("theme '%s' has no %s variant", choice("theme"), mode);

	change_mode(mode);
	free(picked);
	return true;
}

static bool
cmd_accent(const char *name)
{
	Selection s;
	char key[256];
	char **names;
	size_t n;
	char *picked = nullptr;

	selection_load(&s, nullptr, nullptr, true);
	names = theme_accents(s.palette, &n);

	if (!name) {
		picked = pick(names, n, "accent ");
		name = picked;
	} else if (!word_in(names, n, name)) {
		die("theme '%s' [%s] has no colour '%s'", s.theme->name,
		    s.variant->name, name);
	}

	if (name) {
		pathf(key, sizeof(key), "accent.%s.%s", s.theme->name, s.variant->name);
		set_choice(key, name);
	}

	free(picked);
	free_words(names, n);
	selection_free(&s);
	return name != nullptr;
}

static bool
is_var_name(const char *s)
{
	if (!*s)
		return false;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && *s != '_')
			return false;
	return true;
}

/* Saved with the other choices, so `loom reset` forgets them too. A value
 * that breaks a template stops the apply and is not saved. */
static void
cmd_set(char **args, int nargs)
{
	static const char *const own[] = {
		"mode", "theme", "theme_name", "variant", "accent_name", "wallpaper",
		"wallpaper_ext", nullptr
	};
	const char *mode = current_mode();
	char key[256];

	if (nargs > 0 && args[0][0] == '-') {
		if (strcmp(args[0], "--all") == 0)
			mode = nullptr;
		else if (strcmp(args[0], "--dark") == 0)
			mode = "dark";
		else if (strcmp(args[0], "--light") == 0)
			mode = "light";
		else
			argerr("unknown option '%s'", args[0]);
		args++;
		nargs--;
	}

	if (nargs == 0) {
		for (size_t i = 0; i < state->len; i++) {
			const char *name = state->items[i].key, *val = state->items[i].val;
			const char *dot;

			if (strncmp(name, "vars.", 5) != 0 || !*val)
				continue;
			name += 5;
			if ((dot = strchr(name, '.')))
				printf("%s = %s (%.*s)\n", dot + 1, val, (int)(dot - name), name);
			else
				printf("%s = %s\n", name, val);
		}
		return;
	}

	if (nargs > 2)
		argerr("usage: %s set [--all|--dark|--light] [name [value]]", get_name());
	if (!is_var_name(args[0]))
		argerr("a variable name has only letters, digits and _, not '%s'", args[0]);
	for (size_t i = 0; own[i]; i++)
		if (strcmp(args[0], own[i]) == 0)
			argerr("'%s' is loom's own; use its command", args[0]);
	if (nargs == 2 && !*args[1])
		argerr("the value is empty; leave it out to unset %s", args[0]);

	if (mode)
		pathf(key, sizeof(key), "vars.%s.%s", mode, args[0]);
	else
		pathf(key, sizeof(key), "vars.%s", args[0]);
	set_choice(key, nargs == 2 ? args[1] : nullptr);

	if (choice("theme"))
		apply();
	else
		state_save(state);
}

/* Turning an app off leaves its files as they are. */
static void
cmd_app(char **args, int nargs)
{
	char key[256];
	bool on;
	App *a;

	if (nargs != 2 || (strcmp(args[1], "on") != 0 && strcmp(args[1], "off") != 0))
		argerr("usage: %s app name on|off", get_name());
	if (!(a = app_load(config_root, args[0])))
		die("unknown app '%s'", args[0]);

	on = strcmp(args[1], "on") == 0;
	pathf(key, sizeof(key), "app.%s", args[0]);
	set_choice(key, on == a->enabled ? nullptr : args[1]);
	app_free(a);

	if (choice("theme"))
		apply();
	else
		state_save(state);
}

/* Every choice is made first, so a combined command applies once. */
static void
cmd_choose(char **args, int nargs)
{
	for (int i = 0; i < nargs; i++) {
		const char *cmd = args[i];
		const char *arg = nullptr;
		bool ok;

		if (!is_setter(cmd))
			argerr("unknown command '%s'", cmd);
		if (i + 1 < nargs && !is_setter(args[i + 1]))
			arg = args[++i];

		if (strcmp(cmd, "theme") == 0)
			ok = cmd_theme(arg);
		else if (strcmp(cmd, "variant") == 0)
			ok = cmd_variant(arg);
		else if (strcmp(cmd, "mode") == 0)
			ok = cmd_mode(arg);
		else
			ok = cmd_accent(arg);

		if (!ok)
			return;
	}

	apply();
}

static void
cmd_wallpaper(char **args, int nargs)
{
	char dir[TS_PATH_MAX];
	Wallpaper *list;
	size_t n;
	char *image = nullptr;

	if (nargs > 0 && strcmp(args[0], "--current") == 0) {
		image = wallpaper_current();
		printf("%s\n", image ? image : "none");
		free(image);
		return;
	}

	if (nargs > 0 && strcmp(args[0], "--output") == 0) {
		const char *output = ini_get(config, "wallpaper", "output");

		if (nargs != 2)
			argerr("usage: %s wallpaper --output name", get_name());
		image = wallpaper_current();
		if (image && output && *output)
			wallpaper_run(output, image, args[1]);
		free(image);
		return;
	}

	if (nargs > 1)
		argerr("usage: %s wallpaper [image]", get_name());

	wallpaper_dir(dir, sizeof(dir));
	list = wallpaper_list(dir, choice("theme"), current_mode(), &n);

	if (nargs == 1 && access(args[0], F_OK) == 0) {
		image = estrdup(args[0]);
	} else {
		char **labels = emalloc((n ? n : 1) * sizeof(*labels));
		char *label = nullptr;

		for (size_t i = 0; i < n; i++)
			labels[i] = list[i].label;
		if (nargs == 1)
			label = estrdup(args[0]);
		else if (n)
			label = menu_pick(choice("menu") ? choice("menu") : DEFAULT_MENU,
			                  labels, n, "wallpaper ");
		else
			die("no wallpapers found under %s", dir);
		free(labels);

		for (size_t i = 0; label && i < n && !image; i++)
			if (strcmp(list[i].label, label) == 0)
				image = estrdup(list[i].path);
		if (label && !image)
			die("no wallpaper '%s' under %s", label, dir);
		free(label);
	}
	wallpaper_list_free(list, n);

	if (!image)
		return;

	set_wallpaper(image);
	free(image);

	if (choice("theme"))
		apply();
	else
		state_save(state);
}

static void
cmd_reset(void)
{
	static const char *const keys[] = {
		"theme", "accent", "variant.dark", "variant.light"
	};
	const char *mode = ini_get(config, "loom", "mode");

	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		set_choice(keys[i], nullptr);
	for (size_t i = 0; i < state->len; i++)
		if (strncmp(state->items[i].key, "vars.", 5) == 0 ||
		    strncmp(state->items[i].key, "accent.", 7) == 0 ||
		    strncmp(state->items[i].key, "app.", 4) == 0)
			set_choice(state->items[i].key, nullptr);

	/* through change_mode, so the wallpaper follows */
	if (mode && (strcmp(mode, "dark") == 0 || strcmp(mode, "light") == 0))
		change_mode(mode);
	else
		change_mode(DEFAULT_MODE);
	set_choice("mode", nullptr);

	if (choice("theme"))
		apply();
	else
		state_save(state);
}

static void
cmd_get(char **args, int nargs)
{
	Selection s;
	char macro[256];
	char *out, *left;
	KV *vars;

	if (nargs != 1)
		argerr("usage: %s get name[|filters]", get_name());

	selection_load(&s, nullptr, nullptr, true);
	vars = build_vars(&s);

	pathf(macro, sizeof(macro), "@%s@", args[0]);
	out = template_substitute(macro, vars);
	if (template_find_macro(out)) {
		free(out);
		export_env(&s);
		add_command_vars(vars);
		out = template_substitute(macro, vars);
	}
	if ((left = template_find_macro(out)))
		die("'%s' is not set", left);

	printf("%s\n", out);

	free(out);
	kv_free(vars);
	selection_free(&s);
}

static void
json_string(const char *s)
{
	putchar('"');
	for (; *s; s++) {
		if (*s == '"' || *s == '\\')
			printf("\\%c", *s);
		else if ((unsigned char)*s < 0x20)
			printf("\\u%04x", *s);
		else
			putchar(*s);
	}
	putchar('"');
}

/* --json is a Waybar custom module: the mode is the text, alt and class. */
static void
cmd_status(char **args, int nargs)
{
	bool json = nargs == 1 && strcmp(args[0], "--json") == 0;
	char *wallpaper;
	char tooltip[512];
	Selection s;

	if (nargs > 1 || (nargs == 1 && !json))
		argerr("usage: %s status [--json]", get_name());

	if (!selection_load(&s, nullptr, nullptr, false)) {
		if (json)
			printf("{\"text\":\"none\",\"alt\":\"none\",\"class\":\"none\","
			       "\"tooltip\":\"no theme\"}\n");
		else
			printf("theme     none\n");
		return;
	}

	wallpaper = wallpaper_current();

	if (json) {
		pathf(tooltip, sizeof(tooltip), "%s %s, accent %s", s.theme->display,
		      s.variant->name, s.accent);
		printf("{\"text\":");
		json_string(s.variant->mode);
		printf(",\"alt\":");
		json_string(s.variant->mode);
		printf(",\"class\":");
		json_string(s.variant->mode);
		printf(",\"tooltip\":");
		json_string(tooltip);
		printf("}\n");
	} else {
		printf("theme     %s\n"
		       "variant   %s\n"
		       "mode      %s\n"
		       "accent    %s\n"
		       "wallpaper %s\n",
		       s.theme->name, s.variant->name, s.variant->mode, s.accent,
		       wallpaper ? wallpaper : "none");
	}

	free(wallpaper);
	selection_free(&s);
}

static void
cmd_preview(char **args, int nargs)
{
	bool swatches = isatty(STDOUT_FILENO);
	Selection s;

	if (nargs > 2)
		argerr("usage: %s preview [theme [variant]]", get_name());

	selection_load(&s, nargs > 0 ? args[0] : nullptr, nargs > 1 ? args[1] : nullptr,
	               true);

	printf("%s %s (%s)\n", s.theme->display, s.variant->name, s.variant->mode);
	for (size_t i = 0; i < s.palette->len; i++) {
		const char *name = s.palette->items[i].key;
		const char *val = s.palette->items[i].val;
		Color c;

		if (!color_parse(val, &c))
			continue;

		if (swatches)
			printf("\033[48;2;%d;%d;%dm      \033[0m ", (int)c.r, (int)c.g, (int)c.b);
		printf("%-10s %s\n", name, val);
	}

	selection_free(&s);
}

static void
json_bool(const char *key, bool val)
{
	printf("\"%s\":%s", key, val ? "true" : "false");
}

/* A generated theme has no variants here unless it is the current one,
 * which has to be generated anyway. */
static void
json_theme(const char *name, bool current)
{
	bool generated = theme_generated(config_root, name);
	const Variant *used = nullptr;
	Theme *t = nullptr;
	char key[32];

	if (!generated || current) {
		if (!(t = theme_load(config_root, name)))
			die("unknown theme '%s'", name);
	}
	if (t && current) {
		pathf(key, sizeof(key), "variant.%s", current_mode());
		used = theme_pick(t, current_mode(), choice(key));
	}

	printf("{\"name\":");
	json_string(name);
	printf(",\"title\":");
	json_string(t ? t->display : name);
	putchar(',');
	json_bool("generated", generated);
	putchar(',');
	json_bool("current", current);
	printf(",\"variants\":[");

	for (size_t i = 0; t && i < t->nvariants; i++) {
		const Variant *v = &t->variants[i];
		KV *palette = theme_palette(t, v, accent_for(t, v));
		bool first = true;

		printf("%s{\"name\":", i ? "," : "");
		json_string(v->name);
		printf(",\"mode\":");
		json_string(v->mode);
		putchar(',');
		json_bool("current", v == used);
		printf(",\"colors\":{");
		for (size_t c = 0; c < palette->len; c++) {
			Color parsed;

			if (!color_parse(palette->items[c].val, &parsed))
				continue;
			if (!first)
				putchar(',');
			first = false;
			json_string(palette->items[c].key);
			putchar(':');
			json_string(palette->items[c].val);
		}
		printf("}}");
		kv_free(palette);
	}

	printf("]}");
	theme_free(t);
}

/* The variables of the config and of `loom set`, with their value in each
 * mode, or null for a mode the theme doesn't have. */
static void
json_vars(void)
{
	static const char *const modes[] = { "dark", "light" };
	const char *was = current_mode();
	KV *names = kv_create(), *vars[2] = { nullptr, nullptr }, *kv;

	for (size_t m = 0; m < 2; m++) {
		char layers[4][TS_PATH_MAX];
		Selection s;

		if (!selection_load_mode(&s, modes[m], nullptr, nullptr, false))
			break;
		if (strcmp(s.variant->mode, modes[m]) == 0) {
			vars[m] = build_vars(&s);
			pathf(layers[0], sizeof(layers[0]), "vars");
			pathf(layers[1], sizeof(layers[1]), "vars.%s", modes[m]);
			pathf(layers[2], sizeof(layers[2]), "vars.%s", s.theme->name);
			pathf(layers[3], sizeof(layers[3]), "vars.%s.%s", s.theme->name, modes[m]);
			for (size_t l = 0; l < 4; l++)
				if ((kv = ini_section(config, layers[l])))
					for (size_t i = 0; i < kv->len; i++)
						kv_set(names, kv->items[i].key, "");
		}
		selection_free(&s);
	}
	setenv("LOOM_MODE", was, 1);

	for (size_t i = 0; i < state->len; i++) {
		const char *name = state->items[i].key;
		const char *dot;

		if (strncmp(name, "vars.", 5) != 0 || !*state->items[i].val)
			continue;
		dot = strchr(name + 5, '.');
		kv_set(names, dot ? dot + 1 : name + 5, "");
	}

	for (size_t i = 0; i < names->len; i++) {
		const char *name = names->items[i].key;

		printf("%s{\"name\":", i ? "," : "");
		json_string(name);
		for (size_t m = 0; m < 2; m++) {
			const char *val = vars[m] ? kv_get(vars[m], name) : nullptr;
			char own[256], both[256];
			const char *a, *b;

			printf(",\"%s\":", modes[m]);
			if (!val) {
				printf("null");
				continue;
			}
			pathf(own, sizeof(own), "vars.%s.%s", modes[m], name);
			pathf(both, sizeof(both), "vars.%s", name);
			a = kv_get(state, own);
			b = kv_get(state, both);
			printf("{\"value\":");
			json_string(val);
			putchar(',');
			json_bool("chosen", (a && *a) || (b && *b));
			putchar('}');
		}
		putchar('}');
	}

	kv_free(names);
	for (size_t m = 0; m < 2; m++)
		if (vars[m])
			kv_free(vars[m]);
}

static void
json_apps(void)
{
	const char *sep = "";
	char **names;
	Selection s;
	size_t n;
	KV *vars;

	if (!selection_load(&s, nullptr, nullptr, false))
		return;
	vars = build_vars(&s);
	names = app_list(config_root, &n);

	for (size_t i = 0; i < n; i++) {
		App *a = load_app(names[i]);

		if (!a)
			continue;
		printf("%s{\"name\":", sep);
		json_string(names[i]);
		putchar(',');
		json_bool("enabled", a->enabled);
		putchar(',');
		json_bool("installed", app_installed(a, vars));
		putchar('}');
		sep = ",";
		app_free(a);
	}

	free_words(names, n);
	kv_free(vars);
	selection_free(&s);
}

/* Prints an array on one line. Returns false if what has no such list. */
static bool
list_json(const char *what)
{
	const char *sep = "";
	size_t n = 0;

	if (strcmp(what, "themes") == 0) {
		char **names = theme_list(config_root, &n);
		const char *theme = choice("theme");

		setenv("LOOM_MODE", current_mode(), 1);
		putchar('[');
		for (size_t i = 0; i < n; i++, sep = ",") {
			printf("%s", sep);
			json_theme(names[i], theme && strcmp(theme, names[i]) == 0);
		}
		free_words(names, n);
	} else if (strcmp(what, "accents") == 0) {
		Selection s;
		char **names;

		putchar('[');
		if (selection_load(&s, nullptr, nullptr, false)) {
			names = theme_accents(s.palette, &n);
			for (size_t i = 0; i < n; i++, sep = ",") {
				printf("%s{\"name\":", sep);
				json_string(names[i]);
				printf(",\"color\":");
				json_string(kv_get(s.palette, names[i]));
				putchar(',');
				json_bool("current", strcmp(names[i], s.accent) == 0);
				putchar('}');
			}
			free_words(names, n);
			selection_free(&s);
		}
	} else if (strcmp(what, "vars") == 0) {
		putchar('[');
		json_vars();
	} else if (strcmp(what, "apps") == 0) {
		putchar('[');
		json_apps();
	} else if (strcmp(what, "wallpapers") == 0) {
		char dir[TS_PATH_MAX], real[PATH_MAX];
		char *current = wallpaper_current();
		Wallpaper *list;

		wallpaper_dir(dir, sizeof(dir));
		list = wallpaper_list(dir, choice("theme"), current_mode(), &n);
		putchar('[');
		for (size_t i = 0; i < n; i++, sep = ",") {
			printf("%s{\"name\":", sep);
			json_string(list[i].label);
			printf(",\"path\":");
			json_string(list[i].path);
			putchar(',');
			json_bool("current", current && realpath(list[i].path, real) &&
			          strcmp(real, current) == 0);
			putchar('}');
		}
		wallpaper_list_free(list, n);
		free(current);
	} else {
		return false;
	}

	printf("]\n");
	return true;
}

static void
cmd_list(char **args, int nargs)
{
	const char *what = nargs > 0 ? args[0] : "";
	char **names = nullptr;
	size_t n = 0;

	if (nargs == 2 && strcmp(args[1], "--json") == 0 && list_json(what))
		return;

	if (nargs > 2 || (nargs == 2 && strcmp(what, "variants") != 0))
		argerr("usage: %s list themes|variants [theme]|modes|accents|apps|wallpapers|vars",
		       get_name());

	if (strcmp(what, "themes") == 0) {
		names = theme_list(config_root, &n);
	} else if (strcmp(what, "apps") == 0) {
		names = app_list(config_root, &n);
	} else if (strcmp(what, "modes") == 0) {
		printf("dark\nlight\n");
	} else if (strcmp(what, "variants") == 0) {
		Theme *t;
		const char *name = nargs == 2 ? args[1] : choice("theme");

		if (!name)
			return;
		if (!(t = theme_load(config_root, name)))
			die("unknown theme '%s'", name);
		for (size_t i = 0; i < t->nvariants; i++)
			printf("%s\n", t->variants[i].name);
		theme_free(t);
	} else if (strcmp(what, "accents") == 0) {
		Selection s;

		if (!selection_load(&s, nullptr, nullptr, false))
			return;
		names = theme_accents(s.palette, &n);
		selection_free(&s);
	} else if (strcmp(what, "wallpapers") == 0) {
		char dir[TS_PATH_MAX];
		Wallpaper *list;

		wallpaper_dir(dir, sizeof(dir));
		list = wallpaper_list(dir, choice("theme"), current_mode(), &n);
		for (size_t i = 0; i < n; i++)
			printf("%s\n", list[i].label);
		wallpaper_list_free(list, n);
		return;
	} else if (strcmp(what, "vars") == 0) {
		Selection s;
		KV *vars;

		if (!selection_load(&s, nullptr, nullptr, false))
			return;
		vars = build_vars(&s);
		for (size_t i = 0; i < vars->len; i++)
			printf("%s\n", vars->items[i].key);
		kv_free(vars);
		selection_free(&s);
		return;
	} else {
		argerr("usage: %s list themes|variants [theme]|modes|accents|apps|wallpapers|vars",
		       get_name());
	}

	for (size_t i = 0; i < n; i++)
		printf("%s\n", names[i]);
	free_words(names, n);
}

int
main(int argc, char *argv[])
{
	char *wallpaper;
	char **args;
	int ai, nargs;

	set_name(argv[0]);
	config_root_path(config_root, sizeof(config_root));

	for (ai = 1; ai < argc; ai++) {
		if (strcmp(argv[ai], "--config") == 0) {
			if (++ai >= argc)
				argerr("--config needs a directory");
			pathf(config_root, sizeof(config_root), "%s", argv[ai]);
		} else if (strcmp(argv[ai], "-f") == 0 || strcmp(argv[ai], "--force") == 0) {
			force = true;
		} else if (strcmp(argv[ai], "-v") == 0 || strcmp(argv[ai], "--verbose") == 0) {
			verbose = true;
		} else if (strcmp(argv[ai], "-h") == 0 || strcmp(argv[ai], "--help") == 0) {
			usage();
			return 0;
		} else if (strcmp(argv[ai], "--version") == 0) {
			printf("loom %s\n", VERSION);
			return 0;
		} else if (argv[ai][0] == '-') {
			argerr("unknown option '%s'", argv[ai]);
		} else {
			break;
		}
	}
	args = argv + ai + 1;
	nargs = argc - ai - 1;

	config = config_load(config_root);
	state = state_load();

	/* for generated themes, before anything else runs */
	if ((wallpaper = wallpaper_current())) {
		setenv("LOOM_WALLPAPER", wallpaper, 1);
		free(wallpaper);
	}

	if (ai >= argc)
		cmd_choose((char *[]){ (char *)"theme" }, 1);
	else if (is_setter(argv[ai]))
		cmd_choose(argv + ai, argc - ai);
	else if (strcmp(argv[ai], "wallpaper") == 0)
		cmd_wallpaper(args, nargs);
	else if (strcmp(argv[ai], "apply") == 0 && nargs == 0)
		apply();
	else if (strcmp(argv[ai], "reset") == 0 && nargs == 0)
		cmd_reset();
	else if (strcmp(argv[ai], "set") == 0)
		cmd_set(args, nargs);
	else if (strcmp(argv[ai], "app") == 0)
		cmd_app(args, nargs);
	else if (strcmp(argv[ai], "get") == 0)
		cmd_get(args, nargs);
	else if (strcmp(argv[ai], "status") == 0)
		cmd_status(args, nargs);
	else if (strcmp(argv[ai], "preview") == 0)
		cmd_preview(args, nargs);
	else if (strcmp(argv[ai], "list") == 0)
		cmd_list(args, nargs);
	else
		argerr("unknown command '%s'", argv[ai]);

	kv_free(state);
	ini_free(config);
	return 0;
}
