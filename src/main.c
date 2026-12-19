/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app.h"
#include "buf.h"
#include "kv.h"
#include "theme.h"
#include "utils.h"
#include "wallpaper.h"

enum { RD = 0, WR = 1 };
enum { TO_CHILD = 0, FROM_CHILD = 1 };

static void
usage(void)
{
	printf(
	    "usage: %s [-f] [-v] [--config dir] [theme]\n"
	    "       %s --list\n"
	    "       %s --current\n"
	    "       %s [--config dir] wallpaper [image | menu options...]\n"
	    "       %s [--config dir] module list [type]\n"
	    "       %s [--config dir] module current [type]\n"
	    "       %s [--config dir] module set <type> <name>\n"
	    "\n"
	    "-f, --force    write every file and run every reload, even if unchanged\n"
	    "-v, --verbose  print what is written, skipped or unchanged\n"
	    "\n"
	    "With no arguments, prompts (via $MENUCMD, default menu) to pick one\n"
	    "of the themes in <config>/themes and applies it. A known theme name\n"
	    "applies it directly, with no prompt.\n"
	    "\n"
	    "'wallpaper' given an image path installs that image; given nothing\n"
	    "(or only menu options) it prompts with the wallpapers in\n"
	    "<config>/wallpapers/<current theme>, falling back to every wallpaper\n"
	    "under <config>/wallpapers if that theme has none of its own. Either\n"
	    "way the image is copied to <state>/loom/wallpaper and the current\n"
	    "theme is re-applied, so any wallpaper-derived module (e.g. a pywal\n"
	    "palette) regenerates.\n"
	    "\n"
	    "'module' inspects or one-shot overrides a single module type of the\n"
	    "currently applied theme: 'list' names module types (or, given one,\n"
	    "the presets under it); 'current' prints the active preset(s); 'set'\n"
	    "re-renders the current theme with that type swapped to a different\n"
	    "preset, without editing or persisting anything - the next normal\n"
	    "apply reverts to the theme file's own selection.\n",
	    get_name(), get_name(), get_name(), get_name(), get_name(), get_name(),
	    get_name());
}

/* The current-theme marker lives beside the installed wallpaper in the
 * state directory; see state_dir_path() in utils.c. */
static void
state_file_path(char *buf, size_t bufsz)
{
	char dir[TS_PATH_MAX];

	state_dir_path(dir, sizeof(dir));
	pathf(buf, bufsz, "%s/current", dir);
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Lists the *.conf basenames (extension stripped) directly under dir,
 * sorted. Used for both <config>/themes and <config>/apps. */
static char **
list_conf_basenames(const char *dir, size_t *out_n)
{
	DIR *d;
	struct dirent *de;
	char **names = nullptr;
	size_t n = 0, cap = 0;

	d = opendir(dir);
	if (!d) {
		*out_n = 0;
		return nullptr;
	}

	while ((de = readdir(d))) {
		size_t len = strlen(de->d_name);

		if (len <= 5 || strcmp(de->d_name + len - 5, ".conf") != 0)
			continue;

		if (n == cap) {
			cap = cap ? cap * 2 : 8;
			names = erealloc(names, cap * sizeof(*names));
		}
		names[n] = emalloc(len - 5 + 1);
		memcpy(names[n], de->d_name, len - 5);
		names[n][len - 5] = '\0';
		n++;
	}
	closedir(d);

	qsort(names, n, sizeof(*names), cmp_str);
	*out_n = n;
	return names;
}

static bool
is_dir_path(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Lists the directory names directly under dir, sorted, skipping "." and
 * "..". Used to list module types (<config>/modules) and presets
 * (<config>/modules/<type>). */
static char **
list_subdirs(const char *dir, size_t *out_n)
{
	DIR *d;
	struct dirent *de;
	char **names = nullptr;
	size_t n = 0, cap = 0;

	d = opendir(dir);
	if (!d) {
		*out_n = 0;
		return nullptr;
	}

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX];
		struct stat st;

		if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
			continue;

		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
			continue;

		if (n == cap) {
			cap = cap ? cap * 2 : 8;
			names = erealloc(names, cap * sizeof(*names));
		}
		names[n++] = estrdup(de->d_name);
	}
	closedir(d);

	qsort(names, n, sizeof(*names), cmp_str);
	*out_n = n;
	return names;
}

static void
free_names(char **names, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		free(names[i]);
	free(names);
}

static void
write_state(const char *name)
{
	char path[TS_PATH_MAX];
	FILE *fp;

	state_file_path(path, sizeof(path));
	if (ensure_parent_dirs(path) != 0)
		return;

	fp = fopen(path, "w");
	if (!fp) {
		warn("fopen(%s):", path);
		return;
	}
	fprintf(fp, "%s\n", name);
	fclose(fp);
}

static char *
read_state(void)
{
	char path[TS_PATH_MAX];
	FILE *fp;
	char line[256];
	size_t len;

	state_file_path(path, sizeof(path));
	fp = fopen(path, "r");
	if (!fp)
		return nullptr;

	if (!fgets(line, sizeof(line), fp)) {
		fclose(fp);
		return nullptr;
	}
	fclose(fp);

	len = strlen(line);
	if (len && line[len - 1] == '\n')
		line[--len] = '\0';

	if (!len)
		return nullptr;

	return estrdup(line);
}

/* Renders every enabled, allowed app's template(s) under theme t, then
 * writes them and runs each reload command. Shared by a full theme apply
 * and a one-shot `module set` re-render - neither writes state or prints
 * here, that's the caller's call.
 *
 * Deliberately two-phase. Every module source is loaded up front, and
 * every template is rendered into memory, before a single byte is
 * written: a generated palette that fails, or a macro that resolves to
 * nothing, then aborts the whole apply with the session untouched.
 * Interleaving render and write is what let a failed `wal` run put a
 * literal "@BG@" into Xresources and take dwm down with it. */
static void
render_theme(const char *config_root, Theme *t)
{
	char appsdir[TS_PATH_MAX];
	char **appnames, **names;
	App **apps;
	Rendered **rendered;
	size_t napps, nused = 0, nrendered = 0, i;

	pathf(appsdir, sizeof(appsdir), "%s/apps", config_root);
	appnames = list_conf_basenames(appsdir, &napps);
	if (!napps) {
		warn("no apps configured under %s", appsdir);
		free_names(appnames, napps);
		return;
	}

	apps = emalloc(napps * sizeof(*apps));
	names = emalloc(napps * sizeof(*names));
	for (i = 0; i < napps; i++) {
		char apppath[TS_PATH_MAX];
		App *a;

		if (!theme_allows_app(t, appnames[i]))
			continue;

		pathf(apppath, sizeof(apppath), "%s/%s.conf", appsdir, appnames[i]);
		if (!(a = app_parse(apppath, appnames[i]))) {
			warn("could not parse app '%s'", appnames[i]);
			continue;
		}
		if (!a->enabled || !app_installed(a)) {
			app_free(a);
			continue;
		}

		apps[nused] = a;
		names[nused++] = appnames[i];
	}

	/* Loads (and caches) every module layer these apps could ask for,
	 * running each generated source exactly once. Dies here if any of
	 * them fails, before anything downstream has been touched. */
	theme_preload(t, names, nused);

	rendered = emalloc(napps * sizeof(*rendered));
	for (i = 0; i < nused; i++) {
		KV *vars = theme_vars_for_app(t, names[i]);
		Rendered *r = app_render(apps[i], vars, config_root);

		kv_free(vars);
		if (r)
			rendered[nrendered++] = r;
	}

	/* Past this point nothing can fail the apply, so writes and reloads
	 * run as a block. */
	for (i = 0; i < nrendered; i++) {
		app_commit(rendered[i]);
		rendered_free(rendered[i]);
	}

	for (i = 0; i < nused; i++)
		app_free(apps[i]);
	free(apps);
	free(rendered);
	free(names);
	free_names(appnames, napps);
}

static void
apply_theme(const char *config_root, const char *name)
{
	Theme *t;

	t = theme_resolve(config_root, name);
	if (!t)
		die("unknown theme '%s'", name);

	render_theme(config_root, t);
	theme_free(t);

	write_state(name);
	printf("applied theme '%s'\n", name);
}

/* Writes list to the menu command's stdin and returns its trimmed
 * response, or NULL if empty/cancelled. Mirrors the pipe/fork/execvp
 * pattern used by every other menu-driven tool in this ecosystem. */
static char *
run_menu(const char *list, const char *argv[])
{
	char buf[512];
	int p[2][2];
	pid_t pid;
	ssize_t n;
	size_t off, len;
	int status;

	if (pipe(p[TO_CHILD]) < 0 || pipe(p[FROM_CHILD]) < 0)
		die("pipe:");

	pid = fork();
	if (pid < 0) {
		close(p[TO_CHILD][RD]);
		close(p[TO_CHILD][WR]);
		close(p[FROM_CHILD][RD]);
		close(p[FROM_CHILD][WR]);
		die("fork:");
	}

	if (pid == 0) {
		if (dup2(p[TO_CHILD][RD], STDIN_FILENO) < 0)
			_exit(127);
		if (dup2(p[FROM_CHILD][WR], STDOUT_FILENO) < 0)
			_exit(127);

		close(p[TO_CHILD][RD]);
		close(p[TO_CHILD][WR]);
		close(p[FROM_CHILD][RD]);
		close(p[FROM_CHILD][WR]);

		execvp(argv[0], (char **)argv);
		_exit(127);
	}

	close(p[TO_CHILD][RD]);
	close(p[FROM_CHILD][WR]);

	for (off = 0, len = strlen(list); off < len; ) {
		ssize_t w = write(p[TO_CHILD][WR], list + off, len - off);

		if (w < 0) {
			warn("write to menu:");
			break;
		}
		off += (size_t)w;
	}
	close(p[TO_CHILD][WR]);

	n = read(p[FROM_CHILD][RD], buf, sizeof(buf) - 1);
	close(p[FROM_CHILD][RD]);

	waitpid(pid, &status, 0);

	if (n <= 0)
		return nullptr;

	buf[n] = '\0';
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = '\0';

	if (!buf[0])
		return nullptr;

	return estrdup(buf);
}

/* Runs $MENUCMD (default menu) over a newline-separated list with the
 * given prompt, forwarding any extra args the caller was handed straight
 * through to it. Returns the selection, or NULL if the menu was
 * dismissed. */
static char *
menu_pick(const char *list, const char *prompt, char **extra_args, int n_extra)
{
	const char *menucmd_env;
	char **menu_words;
	size_t n_menu_words;
	const char **argv;
	int ai, j, argc_menu;
	char *choice;

	menucmd_env = getenv("MENUCMD");
	menu_words = split_words(menucmd_env && *menucmd_env ? menucmd_env : "menu",
	                          &n_menu_words);

	argc_menu = (int)n_menu_words + 2 + n_extra;
	argv = emalloc((size_t)(argc_menu + 1) * sizeof(*argv));
	ai = 0;
	for (j = 0; j < (int)n_menu_words; j++)
		argv[ai++] = menu_words[j];
	argv[ai++] = "-p";
	argv[ai++] = prompt;
	for (j = 0; j < n_extra; j++)
		argv[ai++] = extra_args[j];
	argv[ai] = nullptr;

	choice = run_menu(list, argv);

	free(argv);
	free_names(menu_words, n_menu_words);

	return choice;
}

static void
pick_and_apply(const char *config_root, char **extra_args, int n_extra)
{
	char themesdir[TS_PATH_MAX];
	char **names;
	size_t n, i;
	Buf list;
	char *choice;

	pathf(themesdir, sizeof(themesdir), "%s/themes", config_root);
	names = list_conf_basenames(themesdir, &n);
	if (!n)
		die("no themes found under %s", themesdir);

	buf_init(&list);
	for (i = 0; i < n; i++) {
		buf_append(&list, names[i], strlen(names[i]));
		buf_append(&list, "\n", 1);
	}
	buf_append(&list, "\0", 1);

	choice = menu_pick(list.data, "Select a theme:", extra_args, n_extra);

	free(list.data);
	free_names(names, n);

	if (!choice)
		return;

	apply_theme(config_root, choice);
	free(choice);
}

/*
 * `loom wallpaper [image | menu options...]`.
 *
 * Absorbed from the old wallpaper-select script. Two differences worth
 * knowing: the image is copied verbatim rather than run through
 * ImageMagick to force a .jpg name (nothing downstream reads the
 * extension - feh and pywal both sniff the content), and setting the
 * background is left to the wallpaper app's reload command rather than
 * being hardcoded here, so the engine still knows nothing about feh.
 */
static void
cmd_wallpaper(const char *config_root, char **args, int nargs)
{
	char *current;
	char *chosen = nullptr;

	current = read_state();

	if (nargs > 0 && args[0][0] != '-') {
		if (nargs > 1)
			argerr("usage: %s [--config dir] wallpaper [image | menu options...]",
			       get_name());
		chosen = estrdup(args[0]);
	} else {
		Wallpaper *list;
		size_t n, i;
		Buf menu;
		char *choice;

		list = wallpaper_list(config_root, current, &n);
		if (!n)
			die("no wallpapers found under %s/wallpapers", config_root);

		buf_init(&menu);
		for (i = 0; i < n; i++) {
			buf_append(&menu, list[i].label, strlen(list[i].label));
			buf_append(&menu, "\n", 1);
		}
		buf_append(&menu, "\0", 1);

		choice = menu_pick(menu.data, "Select your wallpaper:", args, nargs);
		free(menu.data);

		if (choice) {
			for (i = 0; i < n; i++) {
				if (strcmp(list[i].label, choice) == 0) {
					chosen = estrdup(list[i].path);
					break;
				}
			}
			if (!chosen)
				warn("no wallpaper named '%s'", choice);
			free(choice);
		}

		wallpaper_list_free(list, n);

		if (!chosen) { /* dismissed, or typed something that isn't there */
			free(current);
			return;
		}
	}

	wallpaper_install(chosen);
	free(chosen);

	/* Re-apply so a wallpaper-derived palette regenerates and the
	 * wallpaper app's reload puts the new image on the root window. */
	if (current) {
		apply_theme(config_root, current);
		free(current);
	} else {
		warn("no theme applied yet; wallpaper installed but nothing re-rendered");
	}
}

static void
module_usage(void)
{
	argerr(
	    "usage: %s module list [type]\n"
	    "       %s module current [type]\n"
	    "       %s module set <type> <name>",
	    get_name(), get_name(), get_name());
}

static void
cmd_module_list(const char *config_root, char **args, int nargs)
{
	char dir[TS_PATH_MAX];
	char **names;
	size_t n, i;

	if (nargs == 0) {
		pathf(dir, sizeof(dir), "%s/modules", config_root);
	} else {
		pathf(dir, sizeof(dir), "%s/modules/%s", config_root, args[0]);
		if (!is_dir_path(dir))
			die("unknown module type '%s'", args[0]);
	}

	names = list_subdirs(dir, &n);
	for (i = 0; i < n; i++)
		printf("%s\n", names[i]);
	free_names(names, n);
}

static void
cmd_module_current(const char *config_root, char **args, int nargs)
{
	char *current;
	Theme *t;
	size_t i;

	current = read_state();
	if (!current) {
		printf("none\n");
		return;
	}

	t = theme_resolve(config_root, current);
	if (!t)
		die("current theme '%s' no longer exists", current);

	if (nargs > 0) {
		bool found = false;

		for (i = 0; i < t->nmodules; i++) {
			if (strcmp(t->modules[i].type, args[0]) == 0) {
				printf("%s\n", t->modules[i].name);
				found = true;
				break;
			}
		}
		if (!found)
			printf("none\n");
	} else {
		for (i = 0; i < t->nmodules; i++)
			printf("%s = %s\n", t->modules[i].type, t->modules[i].name);
	}

	theme_free(t);
	free(current);
}

static void
cmd_module_set(const char *config_root, char **args, int nargs)
{
	char *current;
	Theme *t;

	if (nargs != 2)
		module_usage();

	current = read_state();
	if (!current)
		die("no theme applied yet; run `%s <name>` first", get_name());

	t = theme_resolve(config_root, current);
	if (!t)
		die("current theme '%s' no longer exists", current);

	theme_override_module(t, config_root, args[0], args[1]);
	render_theme(config_root, t);
	printf("applied theme '%s' with %s = %s\n", current, args[0], args[1]);

	theme_free(t);
	free(current);
}

/* Dispatches `loom module <list|current|set> [args...]`. Unlike a full
 * theme apply, `set` never touches the state file - it's a one-shot
 * re-render, not a persisted choice; the next plain apply reverts to
 * whatever the current theme's own file says. */
static void
cmd_module(const char *config_root, char **args, int nargs)
{
	if (nargs < 1)
		module_usage();

	if (strcmp(args[0], "list") == 0)
		cmd_module_list(config_root, args + 1, nargs - 1);
	else if (strcmp(args[0], "current") == 0)
		cmd_module_current(config_root, args + 1, nargs - 1);
	else if (strcmp(args[0], "set") == 0)
		cmd_module_set(config_root, args + 1, nargs - 1);
	else
		module_usage();
}

int
main(int argc, char *argv[])
{
	char config_root[TS_PATH_MAX];
	int ai = 1;

	set_name(argv[0]);

	config_root_path(config_root, sizeof(config_root));
	for (; ai < argc; ai++) {
		if (strcmp(argv[ai], "--config") == 0 && ai + 1 < argc)
			pathf(config_root, sizeof(config_root), "%s", argv[++ai]);
		else if (strcmp(argv[ai], "-f") == 0 || strcmp(argv[ai], "--force") == 0)
			force = true;
		else if (strcmp(argv[ai], "-v") == 0 || strcmp(argv[ai], "--verbose") == 0)
			verbose = true;
		else
			break;
	}

	if (ai >= argc) {
		pick_and_apply(config_root, nullptr, 0);
		return 0;
	}

	if (strcmp(argv[ai], "-h") == 0 || strcmp(argv[ai], "--help") == 0) {
		usage();
		return 0;
	}

	if (strcmp(argv[ai], "--list") == 0) {
		char themesdir[TS_PATH_MAX];
		char **names;
		size_t n, i;

		pathf(themesdir, sizeof(themesdir), "%s/themes", config_root);
		names = list_conf_basenames(themesdir, &n);
		for (i = 0; i < n; i++)
			printf("%s\n", names[i]);
		free_names(names, n);
		return 0;
	}

	if (strcmp(argv[ai], "--current") == 0) {
		char *cur = read_state();

		printf("%s\n", cur ? cur : "none");
		free(cur);
		return 0;
	}

	if (strcmp(argv[ai], "wallpaper") == 0) {
		cmd_wallpaper(config_root, argv + ai + 1, argc - ai - 1);
		return 0;
	}

	if (strcmp(argv[ai], "module") == 0) {
		cmd_module(config_root, argv + ai + 1, argc - ai - 1);
		return 0;
	}

	{
		char path[TS_PATH_MAX];

		pathf(path, sizeof(path), "%s/themes/%s.conf", config_root, argv[ai]);
		if (access(path, F_OK) == 0)
			apply_theme(config_root, argv[ai]);
		else
			pick_and_apply(config_root, argv + ai, argc - ai);
	}

	return 0;
}
