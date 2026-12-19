/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <fcntl.h>
#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "utils.h"
#include "wallpaper.h"

static constexpr size_t COPY_BUFSZ = 65536;

static const char *const image_exts[] = {
	".jpg", ".jpeg", ".png", ".webp", ".bmp", ".gif", ".tif", ".tiff", nullptr
};

static const char *
name_ext(const char *name)
{
	const char *dot = strrchr(name, '.');

	return (dot && dot[1]) ? dot : nullptr;
}

static bool
is_image_name(const char *name)
{
	const char *ext = name_ext(name);
	size_t i;

	if (!ext)
		return false;

	for (i = 0; image_exts[i]; i++)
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

/* Collects images directly in dir. With descend set, also collects those
 * one level down, labelling them "<subdir>/<file>" - deliberately one
 * level, matching the one-directory-per-theme layout, so a stray deep
 * tree can't turn the menu into a file browser. */
static void
collect_dir(const char *dir, const char *prefix, int descend,
            Wallpaper **list, size_t *n, size_t *cap)
{
	DIR *d;
	struct dirent *de;

	d = opendir(dir);
	if (!d)
		return;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX];
		char label[TS_PATH_MAX];
		struct stat st;

		if (de->d_name[0] == '.')
			continue;

		pathf(path, sizeof(path), "%s/%s", dir, de->d_name);
		if (stat(path, &st) != 0)
			continue;

		if (S_ISDIR(st.st_mode)) {
			if (descend)
				collect_dir(path, de->d_name, 0, list, n, cap);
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

Wallpaper *
wallpaper_list(const char *config_root, const char *theme, size_t *out_n)
{
	char dir[TS_PATH_MAX];
	Wallpaper *list = nullptr;
	size_t n = 0, cap = 0;

	pathf(dir, sizeof(dir), "%s/wallpapers", config_root);

	if (theme && *theme) {
		char themedir[TS_PATH_MAX];

		pathf(themedir, sizeof(themedir), "%s/%s", dir, theme);
		collect_dir(themedir, nullptr, 0, &list, &n, &cap);
	}

	if (!n)
		collect_dir(dir, nullptr, 1, &list, &n, &cap);

	if (n)
		qsort(list, n, sizeof(*list), cmp_wallpaper);

	*out_n = n;
	return list;
}

void
wallpaper_list_free(Wallpaper *list, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		free(list[i].label);
		free(list[i].path);
	}
	free(list);
}

void
wallpaper_path(char *buf, size_t bufsz)
{
	char statedir[TS_PATH_MAX];

	state_dir_path(statedir, sizeof(statedir));
	pathf(buf, bufsz, "%s/wallpaper", statedir);
}

static int
copy_file(const char *src, const char *dst)
{
	char buf[COPY_BUFSZ];
	int in, out;
	ssize_t n;

	in = open(src, O_RDONLY);
	if (in < 0) {
		warn("open(%s):", src);
		return -1;
	}

	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (out < 0) {
		warn("open(%s):", dst);
		close(in);
		return -1;
	}

	while ((n = read(in, buf, sizeof(buf))) > 0) {
		ssize_t off = 0;

		while (off < n) {
			ssize_t w = write(out, buf + off, (size_t)(n - off));

			if (w < 0) {
				warn("write(%s):", dst);
				close(in);
				close(out);
				return -1;
			}
			off += w;
		}
	}

	if (n < 0)
		warn("read(%s):", src);

	close(in);
	if (close(out) != 0) {
		warn("close(%s):", dst);
		return -1;
	}

	return n < 0 ? -1 : 0;
}

/* Removes any wallpaper.* left by a previous install, plus the stable
 * link itself, so switching from a .png to a .jpg doesn't leave the old
 * file sitting in the state directory forever. keep is spared. */
static void
clear_previous(const char *statedir, const char *keep)
{
	DIR *d;
	struct dirent *de;

	d = opendir(statedir);
	if (!d)
		return;

	while ((de = readdir(d))) {
		char path[TS_PATH_MAX];

		if (strncmp(de->d_name, "wallpaper", 9) != 0)
			continue;
		if (de->d_name[9] != '\0' && de->d_name[9] != '.')
			continue;

		pathf(path, sizeof(path), "%s/%s", statedir, de->d_name);
		if (keep && strcmp(path, keep) == 0)
			continue;

		unlink(path);
	}

	closedir(d);
}

void
wallpaper_install(const char *src)
{
	char statedir[TS_PATH_MAX];
	char dest[TS_PATH_MAX];
	char link[TS_PATH_MAX];
	char tmp[TS_PATH_MAX];
	char destname[NAME_MAX + 1];
	char realname[NAME_MAX + 1];
	const char *base, *ext;
	struct stat sst, dst;
	int same;

	if (stat(src, &sst) != 0)
		die("wallpaper %s:", src);
	if (!S_ISREG(sst.st_mode))
		die("wallpaper %s: not a regular file", src);

	state_dir_path(statedir, sizeof(statedir));

	base = strrchr(src, '/');
	base = base ? base + 1 : src;
	ext = name_ext(base);

	/* Handed the stable link itself - which has no extension by design -
	 * take one from whatever it resolves to, so re-installing the
	 * current wallpaper doesn't quietly downgrade wallpaper.png to
	 * wallpaper.img and lose the format in the name. */
	if (!ext) {
		ssize_t n = readlink(src, realname, sizeof(realname) - 1);

		if (n > 0) {
			realname[n] = '\0';
			ext = name_ext(realname);
		}
	}

	/* The extension is carried over so the stored file is still openable
	 * by anything that cares, but nothing depends on it - the stable
	 * "wallpaper" link below is what everything else reads. */
	pathf(destname, sizeof(destname), "wallpaper%s", ext ? ext : ".img");
	pathf(dest, sizeof(dest), "%s/%s", statedir, destname);
	pathf(link, sizeof(link), "%s/wallpaper", statedir);

	if (ensure_parent_dirs(dest) != 0)
		die("could not create %s", statedir);

	/* Re-installing the image already in place (a plain theme re-apply
	 * that passes the stable path back in) must not truncate its own
	 * source out from under itself. */
	same = stat(dest, &dst) == 0 && dst.st_dev == sst.st_dev &&
	       dst.st_ino == sst.st_ino;

	if (!same) {
		pathf(tmp, sizeof(tmp), "%s/.wallpaper.tmp.%d", statedir, (int)getpid());

		if (copy_file(src, tmp) != 0) {
			unlink(tmp);
			die("could not copy %s into %s", src, statedir);
		}

		clear_previous(statedir, nullptr);

		if (rename(tmp, dest) != 0) {
			unlink(tmp);
			die("rename(%s, %s):", tmp, dest);
		}
	} else {
		clear_previous(statedir, dest);
	}

	unlink(link);
	if (symlink(destname, link) != 0)
		die("symlink(%s, %s):", destname, link);

	vinfo("wallpaper: installed %s as %s", src, dest);
}
