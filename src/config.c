/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>

#include "buf.h"
#include "config.h"
#include "utils.h"

static const char *const loom_keys[] = {
	"theme", "mode", "accent", "variant.dark", "variant.light", "menu",
	"on_change", "vars", nullptr
};

static const char *const wallpaper_keys[] = { "dir", "set", "output", nullptr };

static constexpr char STATE_HEADER[] = "# Written by loom. `loom reset` clears it.\n";

static void check_keys(const KV *kv, const char *const *known, const char *path,
                       const char *section);
static void state_path(char *buf, size_t bufsz);

static void
check_keys(const KV *kv, const char *const *known, const char *path,
           const char *section)
{
	for (size_t i = 0; i < kv->len; i++) {
		bool ok = false;

		for (size_t j = 0; known[j] && !ok; j++)
			ok = strcmp(kv->items[i].key, known[j]) == 0;
		if (known == loom_keys && strncmp(kv->items[i].key, "accent.", 7) == 0)
			ok = true;
		if (!ok)
			warn("%s: [%s]: ignoring unknown key '%s'", path, section,
			     kv->items[i].key);
	}
}

Ini *
config_load(const char *config_root)
{
	char path[TS_PATH_MAX];
	Ini *ini;

	pathf(path, sizeof(path), "%s/config.ini", config_root);
	ini = ini_load(path);

	for (size_t i = 0; i < ini->len; i++) {
		const char *name = ini->sections[i].name;
		const KV *kv = ini->sections[i].kv;

		if (strcmp(name, "loom") == 0)
			check_keys(kv, loom_keys, path, name);
		else if (strcmp(name, "wallpaper") == 0)
			check_keys(kv, wallpaper_keys, path, name);
		else if (strcmp(name, "vars") != 0 && strncmp(name, "vars.", 5) != 0)
			warn("%s: ignoring unknown section [%s]", path, *name ? name : "");
	}

	return ini;
}

static void
state_path(char *buf, size_t bufsz)
{
	char dir[TS_PATH_MAX];

	state_dir_path(dir, sizeof(dir));
	pathf(buf, bufsz, "%s/state.ini", dir);
}

KV *
state_load(void)
{
	char path[TS_PATH_MAX];
	KV *state = kv_create(), *kv;
	Ini *ini;

	state_path(path, sizeof(path));
	ini = ini_load(path);
	if ((kv = ini_section(ini, "")))
		for (size_t i = 0; i < kv->len; i++)
			kv_set(state, kv->items[i].key, kv->items[i].val);
	ini_free(ini);

	return state;
}

void
state_save(const KV *state)
{
	char path[TS_PATH_MAX];
	Buf b;

	buf_init(&b);
	buf_append(&b, STATE_HEADER, sizeof(STATE_HEADER) - 1);
	for (size_t i = 0; i < state->len; i++) {
		const KVPair *p = &state->items[i];

		if (!*p->val)
			continue;
		buf_append(&b, p->key, strlen(p->key));
		buf_append(&b, " = ", 3);
		buf_append(&b, p->val, strlen(p->val));
		buf_append(&b, "\n", 1);
	}

	state_path(path, sizeof(path));
	if (write_file_atomic(path, b.data, b.len) != 0)
		warn("could not save the choices to %s", path);
	free(b.data);
}
