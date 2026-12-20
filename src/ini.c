/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "buf.h"
#include "ini.h"
#include "utils.h"

static KV *add_section(Ini *ini, const char *name);

static KV *
add_section(Ini *ini, const char *name)
{
	KV *kv = ini_section(ini, name);

	if (kv)
		return kv;

	if (ini->len == ini->cap) {
		ini->cap = ini->cap ? ini->cap * 2 : 8;
		ini->sections = erealloc(ini->sections, ini->cap * sizeof(*ini->sections));
	}
	ini->sections[ini->len].name = estrdup(name);
	ini->sections[ini->len].kv = kv_create();

	return ini->sections[ini->len++].kv;
}

Ini *
ini_parse(const char *text, const char *path)
{
	Ini *ini = ecalloc(1, sizeof(Ini));
	char *copy, *line, *saveptr;
	KV *cur = nullptr;

	copy = estrdup(text);
	for (line = strtok_r(copy, "\n", &saveptr); line;
	     line = strtok_r(nullptr, "\n", &saveptr)) {
		char *key, *val, *eq;

		key = strtrim(line);
		if (!*key || *key == '#' || *key == ';')
			continue;

		if (*key == '[') {
			char *end = strchr(key, ']');

			if (!end || end[1]) {
				warn("%s: ignoring malformed section: %s", path, key);
				continue;
			}
			*end = '\0';
			cur = add_section(ini, strtrim(key + 1));
			continue;
		}

		if (!(eq = strchr(key, '='))) {
			warn("%s: ignoring malformed line: %s", path, key);
			continue;
		}
		*eq = '\0';
		val = strtrim(eq + 1);
		key = strtrim(key);
		if (!*key)
			continue;

		if (!cur)
			cur = add_section(ini, "");
		kv_set(cur, key, val);
	}
	free(copy);

	return ini;
}

Ini *
ini_load(const char *path)
{
	char *text;
	Ini *ini;

	if (access(path, F_OK) != 0)
		return ecalloc(1, sizeof(Ini));
	if (!(text = read_file(path)))
		die("could not read %s", path);

	ini = ini_parse(text, path);
	free(text);

	return ini;
}

void
ini_free(Ini *ini)
{
	if (!ini)
		return;

	for (size_t i = 0; i < ini->len; i++) {
		free(ini->sections[i].name);
		kv_free(ini->sections[i].kv);
	}
	free(ini->sections);
	free(ini);
}

KV *
ini_section(const Ini *ini, const char *section)
{
	for (size_t i = 0; i < ini->len; i++)
		if (strcmp(ini->sections[i].name, section) == 0)
			return ini->sections[i].kv;

	return nullptr;
}

const char *
ini_get(const Ini *ini, const char *section, const char *key)
{
	KV *kv = ini_section(ini, section);

	return kv ? kv_get(kv, key) : nullptr;
}
