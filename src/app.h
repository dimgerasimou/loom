/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *tmpl;   /* "~/" expanded, else absolute, else relative to config_root */
	char *target; /* path written to, "~/" expanded */
} AppFile;

typedef struct {
	char    *name;
	bool     enabled;
	char    *reload;  /* shell command, run via sh -c after rendering; may be NULL */
	char   **requires; /* commands or paths that must exist, else the app is skipped */
	size_t   nrequires;
	AppFile *files;
	size_t   nfiles;
	size_t   filecap;
} App;

/* One fully rendered file, held in memory until every app has rendered
 * successfully. */
typedef struct {
	char *target;  /* expanded, macro-substituted destination */
	char *content; /* rendered template */
} RenderedFile;

typedef struct {
	char         *name;
	char         *reload; /* macro-substituted; may be NULL */
	RenderedFile *files;
	size_t        nfiles;
} Rendered;

/* Parses an apps/<name>.conf file. Returns NULL if path can't be read. */
App *app_parse(const char *path, const char *name);
void app_free(App *a);

/*
 * True if every "requires =" entry exists: a word containing '/' is a
 * path ("~/" expanded), anything else a command looked up in $PATH.
 */
bool app_installed(const App *a);

/*
 * Renders every [file] entry against vars, without touching the
 * filesystem. Template/target/reload are all macro-substituted too, so
 * they may themselves depend on theme variables (e.g. picking a different
 * template file per style).
 *
 * Dies if any macro can't be resolved. That is the whole reason rendering
 * is split from writing: a leftover "@NAME@" reaching a live config is
 * how a theme switch turns into a dead session - dwm calls die() the
 * moment it can't parse a color out of Xresources. Failing here costs
 * nothing, because nothing has been written yet.
 *
 * Returns NULL for a disabled app. Otherwise a Rendered the caller must
 * rendered_free().
 */
Rendered *app_render(const App *a, const KV *vars, const char *config_root);

/* Writes every rendered file that differs from what is on disk
 * (atomically), then runs the reload command if anything was written. */
void app_commit(const Rendered *r);
void rendered_free(Rendered *r);

