/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_APP_H
#define THEME_SELECTOR_APP_H

#include <stddef.h>

#include "kv.h"

typedef struct {
	char *tmpl;   /* "~/" expanded, else absolute, else relative to config_root */
	char *target; /* path written to, "~/" expanded */
} AppFile;

typedef struct {
	char    *name;
	int      enabled;
	char    *reload;  /* shell command, run via sh -c after rendering; may be NULL */
	AppFile *files;
	size_t   nfiles;
	size_t   filecap;
} App;

/* Parses an apps/<name>.conf file. Returns NULL if path can't be read. */
App *app_parse(const char *path, const char *name);
void app_free(App *a);

/*
 * Renders every [file] entry against vars and writes it to its target
 * (atomically), then runs the reload command if set. A disabled app is a
 * no-op. Template/target/reload are all macro-substituted first, so they
 * may themselves depend on theme variables (e.g. picking a different
 * template file per style).
 */
void app_apply(const App *a, const KV *vars, const char *config_root);

#endif /* THEME_SELECTOR_APP_H */
