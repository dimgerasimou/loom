/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *tmpl;
	char *target;
} AppFile;

typedef struct {
	char    *name;
	bool     enabled;
	char    *reload;
	char   **requires;
	size_t   nrequires;
	AppFile *files;
	size_t   nfiles;
	size_t   filecap;
} App;

typedef struct {
	char *target;
	char *content;
} RenderedFile;

typedef struct {
	char         *name;
	char         *reload;
	RenderedFile *files;
	size_t        nfiles;
} Rendered;

/* Reads <config>/apps/<name>.conf. Returns nullptr if it can't be read. */
App *app_parse(const char *path, const char *name);
void app_free(App *a);

/* True if every "requires =" command is in $PATH and every path (a word
 * with a '/') exists. */
bool app_installed(const App *a);

/*
 * Renders every file of a in memory. Template, target and reload are
 * substituted too, so they can depend on theme variables. Dies if any
 * macro is left unresolved: nothing has been written yet, and a literal
 * "@NAME@" in a live config can take the session down with it.
 *
 * Returns nullptr for a disabled app.
 */
Rendered *app_render(const App *a, const KV *vars, const char *config_root);

/* Writes the files that differ from what is on disk, then runs reload if
 * anything was written. */
void app_commit(const Rendered *r);
void rendered_free(Rendered *r);
