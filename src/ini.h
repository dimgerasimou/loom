/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *name; /* "" for the keys before the first section */
	KV   *kv;
} IniSection;

typedef struct {
	IniSection *sections; /* in file order */
	size_t      len;
	size_t      cap;
} Ini;

/*
 * Parses "[section]" headers and "key = value" lines. Lines starting with
 * '#' or ';' are comments. A section that appears twice is merged into
 * the first. path is only used in warnings.
 */
Ini *ini_parse(const char *text, const char *path);

/* Reads and parses path. Returns an empty Ini if it doesn't exist; dies
 * if it exists and can't be read. */
Ini *ini_load(const char *path);

void ini_free(Ini *ini);

/* Returns the keys of section, or nullptr if there is no such section. */
KV *ini_section(const Ini *ini, const char *section);

/* Returns the value of key in section, or nullptr. */
const char *ini_get(const Ini *ini, const char *section, const char *key);
