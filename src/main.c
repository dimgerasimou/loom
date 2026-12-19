/* loom
 * Copyright (c) 2026 Dimitris Gerasimou
 * Licensed under the GNU General Public License v3.
 *
 * Applies a theme to any number of apps. A theme picks presets of modules
 * (sets of variables, such as a palette), and every app's templates are
 * rendered against those variables and its reload command is run. loom
 * knows nothing about any app: everything is read from ~/.config/loom.
 *
 * An apply renders every template in memory first and writes nothing
 * until all of them succeeded, so a broken palette leaves every app as it
 * was.
 *
 * It also picks wallpapers, and re-applies the theme so a palette made
 * from the wallpaper follows it.
 *
 * To understand everything, start reading main().
 */

#define _XOPEN_SOURCE 700

#include <dirent.h>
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

static constexpr char DEFAULT_MENU[] = "fuzzel --dmenu";

enum { RD = 0, WR = 1 };
enum { TO_CHILD = 0, FROM_CHILD = 1 };

static void   usage(void);
static void   state_file_path(char *buf, size_t bufsz);
static int    cmp_str(const void *a, const void *b);
static char **list_conf_basenames(const char *dir, size_t *out_n);
static char **list_subdirs(const char *dir, size_t *out_n);
static bool   is_dir_path(const char *path);
static void   write_state(const char *name);
static char  *read_state(void);
static void   render_theme(const char *config_root, Theme *t);
static void   apply_theme(const char *config_root, const char *name);
static char  *run_menu(const char *list, const char *argv[]);
static char  *menu_pick(const char *list, const char *prompt, char **extra_args, int n_extra);
static void   pick_and_apply(const char *config_root, char **extra_args, int n_extra);
static char  *pick_wallpaper(const char *dir, const char *theme, char **args, int nargs);
static void   cmd_wallpaper(const char *config_root, char **args, int nargs);
static void   module_usage(void);
static void   cmd_module_list(const char *config_root, char **args, int nargs);
static void   cmd_module_current(const char *config_root, char **args, int nargs);
static void   cmd_module_set(const char *config_root, char **args, int nargs);
static void   cmd_module(const char *config_root, char **args, int nargs);

static void
usage(void)
{
	const char *n = get_name();

	printf("usage: %s [-f] [-v] [--config dir] [theme | menu options...]\n"
	       "       %s --list | --current\n"
	       "       %s wallpaper [image | --output name | --current | menu options...]\n"
	       "       %s module list [type]\n"
	       "       %s module current [type]\n"
	       "       %s module set <type> <name>\n"
	       "\n"
	       "With no theme, picks one with $MENUCMD (default fuzzel --dmenu) and applies it.\n"
	       "\n"
	       "  -f, --force         write every file and run every reload, even if unchanged\n"
	       "  -v, --verbose       print what is written, skipped or unchanged\n"
	       "  --config dir        use dir instead of ~/.config/loom\n"
	       "  --list              print the configured themes\n"
	       "  --current           print the applied theme\n"
	       "\n"
	       "  wallpaper           pick a wallpaper, set it and re-apply the theme\n"
	       "  wallpaper image     same, with image\n"
	       "  wallpaper --output name\n"
	       "                      set the current wallpaper on output name\n"
	       "  wallpaper --current print the current wallpaper\n"
	       "\n"
	       "  module list         print the module types, or the presets of one\n"
	       "  module current      print the applied theme's presets\n"
	       "  module set          apply the theme once with another preset\n",
	       n, n, n, n, n, n);
}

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

static char **
list_conf_basenames(const char *dir, size_t *out_n)
{
	DIR *d;
	struct dirent *de;
	char **names = nullptr;
	size_t n = 0, cap = 0;

	*out_n = 0;
	if (!(d = opendir(dir)))
		return nullptr;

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

	if (n)
		qsort(names, n, sizeof(*names), cmp_str);
	*out_n = n;
	return names;
}

static char **
list_subdirs(const char *dir, size_t *out_n)
{
	DIR *d;
	struct dirent *de;
	char **names = nullptr;
	size_t n = 0, cap = 0;

	*out_n = 0;
	if (!(d = opendir(dir)))
		return nullptr;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX];

		if (de->d_name[0] == '.')
			continue;

		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (!is_dir_path(path))
			continue;

		if (n == cap) {
			cap = cap ? cap * 2 : 8;
			names = erealloc(names, cap * sizeof(*names));
		}
		names[n++] = estrdup(de->d_name);
	}
	closedir(d);

	if (n)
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

static void
write_state(const char *name)
{
	char path[TS_PATH_MAX];
	FILE *fp;

	state_file_path(path, sizeof(path));
	if (ensure_parent_dirs(path) != 0)
		return;

	if (!(fp = fopen(path, "w"))) {
		warn("fopen(%s):", path);
		return;
	}
	fprintf(fp, "%s\n", name);
	fclose(fp);
}

static char *
read_state(void)
{
	char path[TS_PATH_MAX], line[256];
	FILE *fp;
	size_t len;

	state_file_path(path, sizeof(path));
	if (!(fp = fopen(path, "r")))
		return nullptr;

	if (!fgets(line, sizeof(line), fp)) {
		fclose(fp);
		return nullptr;
	}
	fclose(fp);

	len = strlen(line);
	if (len && line[len - 1] == '\n')
		line[--len] = '\0';

	return len ? estrdup(line) : nullptr;
}

static void
render_theme(const char *config_root, Theme *t)
{
	char appsdir[TS_PATH_MAX];
	char **appnames, **names;
	char *wallpaper;
	App **apps;
	Rendered **rendered;
	size_t napps, nused = 0, nrendered = 0, i;

	pathf(appsdir, sizeof(appsdir), "%s/apps", config_root);
	appnames = list_conf_basenames(appsdir, &napps);
	if (!napps) {
		warn("no apps configured under %s", appsdir);
		return;
	}

	if ((wallpaper = wallpaper_current())) {
		kv_set(t->base, "WALLPAPER", wallpaper);
		free(wallpaper);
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

	theme_preload(t, names, nused);

	rendered = emalloc(napps * sizeof(*rendered));
	for (i = 0; i < nused; i++) {
		KV *vars = theme_vars_for_app(t, names[i]);
		Rendered *r = app_render(apps[i], vars, config_root);

		kv_free(vars);
		if (r)
			rendered[nrendered++] = r;
	}

	/* everything rendered: nothing past here can fail the apply */
	for (i = 0; i < nrendered; i++) {
		app_commit(rendered[i]);
		rendered_free(rendered[i]);
	}

	for (i = 0; i < nused; i++)
		app_free(apps[i]);
	free(apps);
	free(rendered);
	free(names);
	free_words(appnames, napps);
}

static void
apply_theme(const char *config_root, const char *name)
{
	Theme *t;

	if (!(t = theme_resolve(config_root, name)))
		die("unknown theme '%s'", name);

	render_theme(config_root, t);
	theme_free(t);

	write_state(name);
	printf("applied theme '%s'\n", name);
}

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

	if ((pid = fork()) < 0)
		die("fork:");

	if (pid == 0) {
		if (dup2(p[TO_CHILD][RD], STDIN_FILENO) < 0 ||
		    dup2(p[FROM_CHILD][WR], STDOUT_FILENO) < 0)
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

	if (WIFEXITED(status) && WEXITSTATUS(status) == 127) {
		warn("could not run the menu '%s'; set $MENUCMD", argv[0]);
		return nullptr;
	}

	if (n <= 0)
		return nullptr;

	buf[n] = '\0';
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = '\0';

	return buf[0] ? estrdup(buf) : nullptr;
}

static char *
menu_pick(const char *list, const char *prompt, char **extra_args, int n_extra)
{
	const char *env = getenv("MENUCMD");
	const char **argv;
	char **words;
	size_t nwords;
	int ai = 0;
	char *choice;

	words = split_words(env && *env ? env : DEFAULT_MENU, &nwords);

	argv = emalloc((nwords + 3 + (size_t)n_extra) * sizeof(*argv));
	for (size_t j = 0; j < nwords; j++)
		argv[ai++] = words[j];
	argv[ai++] = "-p";
	argv[ai++] = prompt;
	for (int j = 0; j < n_extra; j++)
		argv[ai++] = extra_args[j];
	argv[ai] = nullptr;

	choice = run_menu(list, argv);

	free(argv);
	free_words(words, nwords);

	return choice;
}

static void
pick_and_apply(const char *config_root, char **extra_args, int n_extra)
{
	char themesdir[TS_PATH_MAX];
	char **names;
	size_t n;
	Buf list;
	char *choice;

	pathf(themesdir, sizeof(themesdir), "%s/themes", config_root);
	names = list_conf_basenames(themesdir, &n);
	if (!n)
		die("no themes found under %s", themesdir);

	buf_init(&list);
	for (size_t i = 0; i < n; i++) {
		buf_append(&list, names[i], strlen(names[i]));
		buf_append(&list, "\n", 1);
	}
	buf_append(&list, "\0", 1);

	choice = menu_pick(list.data, "theme ", extra_args, n_extra);

	free(list.data);
	free_words(names, n);

	if (!choice)
		return;

	apply_theme(config_root, choice);
	free(choice);
}

static char *
pick_wallpaper(const char *dir, const char *theme, char **args, int nargs)
{
	Wallpaper *list;
	size_t n;
	Buf menu;
	char *choice, *chosen = nullptr;

	list = wallpaper_list(dir, theme, &n);
	if (!n)
		die("no wallpapers found under %s", dir);

	buf_init(&menu);
	for (size_t i = 0; i < n; i++) {
		buf_append(&menu, list[i].label, strlen(list[i].label));
		buf_append(&menu, "\n", 1);
	}
	buf_append(&menu, "\0", 1);

	choice = menu_pick(menu.data, "wallpaper ", args, nargs);
	free(menu.data);

	if (choice) {
		for (size_t i = 0; i < n && !chosen; i++)
			if (strcmp(list[i].label, choice) == 0)
				chosen = estrdup(list[i].path);
		if (!chosen)
			warn("no wallpaper named '%s'", choice);
		free(choice);
	}

	wallpaper_list_free(list, n);
	return chosen;
}

static void
cmd_wallpaper(const char *config_root, char **args, int nargs)
{
	WallpaperConfig wc;
	char *current, *image;

	if (nargs > 0 && strcmp(args[0], "--current") == 0) {
		image = wallpaper_current();
		printf("%s\n", image ? image : "none");
		free(image);
		return;
	}

	wallpaper_config_load(config_root, &wc);

	if (nargs > 0 && strcmp(args[0], "--output") == 0) {
		if (nargs != 2)
			argerr("usage: %s wallpaper --output name", get_name());
		image = wallpaper_current();
		if (image && wc.output)
			wallpaper_run(wc.output, image, args[1]);
		free(image);
		wallpaper_config_free(&wc);
		return;
	}

	current = read_state();

	if (nargs > 0 && args[0][0] != '-') {
		if (nargs > 1)
			argerr("usage: %s wallpaper [image | menu options...]", get_name());
		image = estrdup(args[0]);
	} else if (!(image = pick_wallpaper(wc.dir, current, args, nargs))) {
		free(current);
		wallpaper_config_free(&wc);
		return;
	}

	wallpaper_install(image);
	free(image);

	if ((image = wallpaper_current())) {
		setenv("LOOM_WALLPAPER", image, 1);
		if (wc.set)
			wallpaper_run(wc.set, image, nullptr);
		free(image);
	}

	if (current)
		apply_theme(config_root, current);

	free(current);
	wallpaper_config_free(&wc);
}

static void
module_usage(void)
{
	argerr("usage: %s module list [type]\n"
	       "       %s module current [type]\n"
	       "       %s module set <type> <name>",
	       get_name(), get_name(), get_name());
}

static void
cmd_module_list(const char *config_root, char **args, int nargs)
{
	char dir[TS_PATH_MAX];
	char **names;
	size_t n;

	if (nargs == 0) {
		pathf(dir, sizeof(dir), "%s/modules", config_root);
	} else {
		pathf(dir, sizeof(dir), "%s/modules/%s", config_root, args[0]);
		if (!is_dir_path(dir))
			die("unknown module type '%s'", args[0]);
	}

	names = list_subdirs(dir, &n);
	for (size_t i = 0; i < n; i++)
		printf("%s\n", names[i]);
	free_words(names, n);
}

static void
cmd_module_current(const char *config_root, char **args, int nargs)
{
	char *current;
	Theme *t;
	bool found = false;

	if (!(current = read_state())) {
		printf("none\n");
		return;
	}

	if (!(t = theme_resolve(config_root, current)))
		die("current theme '%s' no longer exists", current);

	for (size_t i = 0; i < t->nmodules; i++) {
		if (nargs == 0) {
			printf("%s = %s\n", t->modules[i].type, t->modules[i].name);
		} else if (strcmp(t->modules[i].type, args[0]) == 0) {
			printf("%s\n", t->modules[i].name);
			found = true;
			break;
		}
	}
	if (nargs > 0 && !found)
		printf("none\n");

	theme_free(t);
	free(current);
}

/* Not saved: the next plain apply uses the theme file's preset again. */
static void
cmd_module_set(const char *config_root, char **args, int nargs)
{
	char *current;
	Theme *t;

	if (nargs != 2)
		module_usage();

	if (!(current = read_state()))
		die("no theme applied yet; run `%s <name>` first", get_name());

	if (!(t = theme_resolve(config_root, current)))
		die("current theme '%s' no longer exists", current);

	theme_override_module(t, config_root, args[0], args[1]);
	render_theme(config_root, t);
	printf("applied theme '%s' with %s = %s\n", current, args[0], args[1]);

	theme_free(t);
	free(current);
}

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
	char config_root[TS_PATH_MAX], path[TS_PATH_MAX];
	char *wallpaper;
	int ai;

	set_name(argv[0]);

	config_root_path(config_root, sizeof(config_root));
	for (ai = 1; ai < argc; ai++) {
		if (strcmp(argv[ai], "--config") == 0 && ai + 1 < argc)
			pathf(config_root, sizeof(config_root), "%s", argv[++ai]);
		else if (strcmp(argv[ai], "-f") == 0 || strcmp(argv[ai], "--force") == 0)
			force = true;
		else if (strcmp(argv[ai], "-v") == 0 || strcmp(argv[ai], "--verbose") == 0)
			verbose = true;
		else
			break;
	}

	/* for palette generators and reload commands */
	if ((wallpaper = wallpaper_current())) {
		setenv("LOOM_WALLPAPER", wallpaper, 1);
		free(wallpaper);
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
		char **names;
		size_t n;

		pathf(path, sizeof(path), "%s/themes", config_root);
		names = list_conf_basenames(path, &n);
		for (size_t i = 0; i < n; i++)
			printf("%s\n", names[i]);
		free_words(names, n);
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

	pathf(path, sizeof(path), "%s/themes/%s.conf", config_root, argv[ai]);
	if (access(path, F_OK) == 0)
		apply_theme(config_root, argv[ai]);
	else
		pick_and_apply(config_root, argv + ai, argc - ai);

	return 0;
}
