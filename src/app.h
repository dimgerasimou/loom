/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *src;    /* the template */
	char *target; /* where it is written, before substitution */
} AppFile;

/*
 * <config>/apps/<name>/: every file in it is a template, rendered to the
 * same path under dir. app.ini, if present, is the app's settings.
 */
typedef struct {
	char    *name;
	bool     enabled;
	char    *dir;      /* ~/.config/<name> unless app.ini says otherwise */
	char    *reload;
	char   **requires;
	size_t   nrequires;
	KV      *vars;     /* win over loom's in this app's files; may be nullptr */
	AppFile *files;
	size_t   nfiles;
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

/* Returns the names of the folders in <config>/apps, sorted. */
char **app_list(const char *config_root, size_t *out_n);

/* Reads <config>/apps/<name>. Returns nullptr if there is no such app. */
App *app_load(const char *config_root, const char *name);
void app_free(App *a);

/* False if a "requires =" word is missing from $PATH (a command) or the disk
 * (a path), or, without "requires =", if its dir doesn't exist. */
bool app_installed(const App *a, const KV *vars);

/*
 * Renders every file of a in memory. Targets and reload are substituted
 * too. Dies if any macro is left unresolved: nothing has been written yet,
 * and a literal "@name@" in a live config can take the session down.
 *
 * Returns nullptr if a is disabled or not installed.
 */
Rendered *app_render(const App *a, const KV *vars);

/* Writes the files that differ from what is on disk (all of them with
 * --force), then runs reload if anything was written. Returns true if
 * anything was written. */
bool app_commit(const Rendered *r);
void rendered_free(Rendered *r);
