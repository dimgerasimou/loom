/* See LICENSE file for copyright and license details. */

#ifndef LOOM_THEME_H
#define LOOM_THEME_H

#include <stddef.h>

#include "kv.h"

/* One already-loaded file under a module preset's directory, kept so a
 * generated source (an executable that shells out to something slow, or
 * something with side effects) runs exactly once per apply no matter how
 * many apps end up asking for it. kv is NULL when the file doesn't
 * exist - a cached "this layer contributes nothing". */
typedef struct {
	char *file;
	KV   *kv;
} SourceCache;

/* One selected module preset: config_root/modules/<type>/<name>. */
typedef struct {
	char *type; /* e.g. "palette" */
	char *name; /* the selected preset, e.g. "nord" - kept for display */
	char *dir;  /* config_root/modules/<type>/<name>, a directory */

	SourceCache *cache;
	size_t       ncache;
	size_t       cachecap;
} ModuleRef;

typedef struct {
	ModuleRef *modules;
	size_t     nmodules;
	size_t     modulecap;
	KV        *overrides; /* this theme's literal overrides; always win */
	char     **apps;      /* NULL if unrestricted, else an allowlist of app names */
	size_t     napps;
} Theme;

/*
 * Resolves themes/<name>.conf under config_root. Each "key = value" line
 * is a module selection if config_root/modules/<key> is a directory
 * (value names the preset under it), the reserved "apps" allowlist, or
 * otherwise a literal override. Modules are selected in the order they
 * appear in the file - see theme_vars_for_app(). A theme may select zero,
 * one, or many modules.
 *
 * Returns NULL if themes/<name>.conf doesn't exist. Dies on any other
 * config error (a module preset directory that doesn't exist, etc.)
 * since those are unambiguous misconfigurations worth a clear, immediate
 * message.
 */
Theme *theme_resolve(const char *config_root, const char *name);
void   theme_free(Theme *t);

/*
 * Overrides (or adds, if t doesn't already select that type) t's choice
 * for module type `type` to preset `name`, in place. Dies if
 * config_root/modules/<type>/<name> doesn't exist. Does not persist
 * anything to disk - it only affects this in-memory Theme.
 */
void theme_override_module(Theme *t, const char *config_root,
                            const char *type, const char *name);

/*
 * Loads and caches every module layer the given apps could need, up
 * front. Dies - before the caller has written anything anywhere - if any
 * source fails, which is the whole point: a generated palette that can't
 * generate should leave the session exactly as it found it, not render
 * every app against an empty variable set.
 */
void theme_preload(Theme *t, char *const *app_names, size_t napps);

/* True if app_name is allowed by t's "apps =" allowlist (or none is set). */
int    theme_allows_app(const Theme *t, const char *app_name);

/*
 * Resolves the variable set app_name sees under theme t: for each
 * selected module, in declaration order, common then <app_name> (later
 * modules win on collision), then t's own overrides - always last,
 * always highest priority. Each layer is optional.
 *
 * Within any layer's values, "@NAME@" may reference a variable already
 * set by an earlier-merged layer or an earlier line in the same file -
 * see merge_expanded() in theme.c. This is the same macro syntax and
 * lookup template_substitute() uses for app templates, so a palette can
 * define ACCENT in terms of BACKGROUND, or a later module (e.g. a style)
 * can reference a color an earlier one (e.g. a palette) set.
 *
 * t is non-const because each module layer is loaded once and cached on
 * it; a source that failed is fatal, exactly as in theme_preload().
 *
 * Returns a newly created KV the caller must kv_free().
 */
KV *theme_vars_for_app(Theme *t, const char *app_name);

#endif /* LOOM_THEME_H */
