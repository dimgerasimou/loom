/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_THEME_H
#define THEME_SELECTOR_THEME_H

#include <stddef.h>

#include "kv.h"

typedef struct {
	char   *style_dir;   /* config_root/styles/<name>, a directory */
	char   *palette_dir; /* config_root/palettes/<name>, a directory */
	KV     *overrides;   /* this theme's literal overrides; always win */
	char  **apps;        /* NULL if unrestricted, else an allowlist of app names */
	size_t  napps;
} Theme;

/*
 * Resolves themes/<name>.conf under config_root: records which palette and
 * style directory it uses and its own literal overrides. Actual variable
 * resolution is deferred to theme_vars_for_app(), since each app can see
 * a different set of variables.
 *
 * Returns NULL if themes/<name>.conf doesn't exist. Dies on any other
 * config error (missing palette=/style=, or a palette/style directory that
 * doesn't exist) since those are unambiguous misconfigurations worth a
 * clear, immediate message.
 */
Theme *theme_resolve(const char *config_root, const char *name);
void   theme_free(Theme *t);

/* True if app_name is allowed by t's "apps =" allowlist (or none is set). */
int    theme_allows_app(const Theme *t, const char *app_name);

/*
 * Resolves the variable set app_name sees under theme t: style/common,
 * then style/<app_name>, then palette/common, then palette/<app_name>,
 * then t's own overrides - each layer optional, later layers win on
 * collision. Returns a newly created KV the caller must kv_free().
 */
KV *theme_vars_for_app(const Theme *t, const char *app_name);

#endif /* THEME_SELECTOR_THEME_H */
