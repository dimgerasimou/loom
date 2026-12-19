/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

/* A loaded module file, kept so a generator runs once per apply.
 * kv is nullptr when the file doesn't exist. */
typedef struct {
	char *file;
	KV   *kv;
} SourceCache;

/* One selected preset: <config>/modules/<type>/<name>. */
typedef struct {
	char *type;
	char *name;
	char *dir;

	SourceCache *cache;
	size_t       ncache;
	size_t       cachecap;
} ModuleRef;

typedef struct {
	ModuleRef *modules;   /* in the order the theme file lists them */
	size_t     nmodules;
	size_t     modulecap;
	KV        *base;      /* set by loom itself, e.g. WALLPAPER; lowest priority */
	KV        *overrides; /* the theme's own values; highest priority */
	char     **apps;      /* "apps =" allowlist, or nullptr for every app */
	size_t     napps;
} Theme;

/*
 * Reads <config>/themes/<name>.conf. A key naming a directory under
 * <config>/modules selects a preset, "apps" is the allowlist, anything
 * else is an override.
 *
 * Returns nullptr if the theme doesn't exist. Dies if a selected preset
 * doesn't.
 */
Theme *theme_resolve(const char *config_root, const char *name);
void   theme_free(Theme *t);

/* Selects preset name for type, in memory only. Dies if it doesn't exist. */
void theme_override_module(Theme *t, const char *config_root,
                           const char *type, const char *name);

/* Loads every module file the given apps can use. Dies if a generator
 * fails, before anything has been written. */
void theme_preload(Theme *t, char *const *app_names, size_t napps);

bool theme_allows_app(const Theme *t, const char *app_name);

/*
 * Returns the variables app_name sees, newly allocated: the base values,
 * then for each module its common file and its app_name file, then the
 * overrides. Later layers win, and a value may use "@NAME@" to refer to
 * anything set before it.
 */
KV *theme_vars_for_app(Theme *t, const char *app_name);
