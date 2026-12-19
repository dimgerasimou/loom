/* See LICENSE file for copyright and license details. */

#define _XOPEN_SOURCE 700

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "source.h"
#include "utils.h"
#include "wallpaper.h"

static const char *const image_exts[] = {
	".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif", ".tif", ".tiff", nullptr
};

static bool is_image_name(const char *name);
static int  cmp_wallpaper(const void *a, const void *b);
static void add_entry(Wallpaper **list, size_t *n, size_t *cap,
                      const char *label, const char *path);
static void collect_dir(const char *dir, const char *prefix, bool descend,
                        Wallpaper **list, size_t *n, size_t *cap);
static void link_path(char *buf, size_t bufsz);

static bool
is_image_name(const char *name)
{
	const char *ext = strrchr(name, '.');

	if (!ext)
		return false;

	for (size_t i = 0; image_exts[i]; i++)
		if (strcasecmp(ext, image_exts[i]) == 0)
			return true;

	return false;
}

static int
cmp_wallpaper(const void *a, const void *b)
{
	return strcmp(((const Wallpaper *)a)->label, ((const Wallpaper *)b)->label);
}

static void
add_entry(Wallpaper **list, size_t *n, size_t *cap, const char *label,
          const char *path)
{
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 8;
		*list = erealloc(*list, *cap * sizeof(**list));
	}
	(*list)[*n].label = estrdup(label);
	(*list)[*n].path = estrdup(path);
	(*n)++;
}

/* Only one level down, so the menu stays a list and not a file browser. */
static void
collect_dir(const char *dir, const char *prefix, bool descend,
            Wallpaper **list, size_t *n, size_t *cap)
{
	DIR *d;
	struct dirent *de;

	if (!(d = opendir(dir)))
		return;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX], label[TS_PATH_MAX];
		struct stat st;

		if (de->d_name[0] == '.')
			continue;

		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (stat(path, &st) != 0)
			continue;

		if (S_ISDIR(st.st_mode)) {
			if (descend)
				collect_dir(path, de->d_name, false, list, n, cap);
			continue;
		}

		if (!S_ISREG(st.st_mode) || !is_image_name(de->d_name))
			continue;

		if (prefix)
			pathf(label, sizeof(label), "%s/%s", prefix, de->d_name);
		else
			pathf(label, sizeof(label), "%s", de->d_name);

		add_entry(list, n, cap, label, path);
	}

	closedir(d);
}

static void
link_path(char *buf, size_t bufsz)
{
	char statedir[TS_PATH_MAX];

	state_dir_path(statedir, sizeof(statedir));
	pathf(buf, bufsz, "%s/wallpaper", statedir);
}

void
wallpaper_config_load(const char *config_root, WallpaperConfig *wc)
{
	char path[TS_PATH_MAX];
	const char *v;
	KV *kv = nullptr;

	*wc = (WallpaperConfig){ 0 };

	pathf(path, sizeof(path), "%s/wallpaper.conf", config_root);
	if (access(path, F_OK) == 0 && !(kv = load_kv_source(path)))
		die("could not read %s", path);

	if (kv && (v = kv_get(kv, "dir")) && *v) {
		wc->dir = expand_home(v);
	} else {
		pathf(path, sizeof(path), "%s/wallpapers", config_root);
		wc->dir = estrdup(path);
	}
	if (kv && (v = kv_get(kv, "set")) && *v)
		wc->set = estrdup(v);
	if (kv && (v = kv_get(kv, "output")) && *v)
		wc->output = estrdup(v);

	kv_free(kv);
}

void
wallpaper_config_free(WallpaperConfig *wc)
{
	free(wc->dir);
	free(wc->set);
	free(wc->output);
}

Wallpaper *
wallpaper_list(const char *dir, const char *theme, size_t *out_n)
{
	Wallpaper *list = nullptr;
	size_t n = 0, cap = 0;

	if (theme && *theme) {
		char themedir[TS_PATH_MAX];

		pathf(themedir, sizeof(themedir), "%s/%s", dir, theme);
		collect_dir(themedir, nullptr, false, &list, &n, &cap);
	}

	if (!n)
		collect_dir(dir, nullptr, true, &list, &n, &cap);

	if (n)
		qsort(list, n, sizeof(*list), cmp_wallpaper);

	*out_n = n;
	return list;
}

void
wallpaper_list_free(Wallpaper *list, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		free(list[i].label);
		free(list[i].path);
	}
	free(list);
}

void
wallpaper_install(const char *image)
{
	char real[PATH_MAX], link[TS_PATH_MAX], tmp[TS_PATH_MAX + 16];
	struct stat st;

	if (!realpath(image, real))
		die("wallpaper %s:", image);
	if (stat(real, &st) != 0 || !S_ISREG(st.st_mode) || access(real, R_OK) != 0)
		die("wallpaper %s: not a readable file", image);

	link_path(link, sizeof(link));
	if (ensure_parent_dirs(link) != 0)
		die("could not create the directory of %s", link);

	pathf(tmp, sizeof(tmp), "%s.tmp.%d", link, (int)getpid());
	unlink(tmp);
	if (symlink(real, tmp) != 0)
		die("symlink(%s):", tmp);
	if (rename(tmp, link) != 0) {
		unlink(tmp);
		die("rename(%s, %s):", tmp, link);
	}

	vinfo("wallpaper: %s", real);
}

char *
wallpaper_current(void)
{
	char link[TS_PATH_MAX];

	link_path(link, sizeof(link));
	return realpath(link, nullptr);
}

int
wallpaper_run(const char *cmd, const char *image, const char *output)
{
	int rc;

	setenv("LOOM_WALLPAPER", image, 1);
	if (output)
		setenv("LOOM_OUTPUT", output, 1);

	rc = system(cmd);
	unsetenv("LOOM_OUTPUT");

	if (rc == -1)
		warn("could not run '%s':", cmd);
	else if (rc != 0)
		warn("'%s' exited with status %d", cmd, WEXITSTATUS(rc));

	return rc;
}
