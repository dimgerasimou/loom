/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_TEMPLATE_H
#define THEME_SELECTOR_TEMPLATE_H

#include "kv.h"

/*
 * Substitutes every "@NAME@" occurrence found in text with vars' value for
 * NAME. A NAME not present in vars is left untouched, "@" included. Macro
 * names never cross a newline, so a stray unmatched '@' can't swallow the
 * rest of the file looking for its pair.
 *
 * Returns a newly malloc'd, NUL-terminated string; caller frees it.
 */
char *template_substitute(const char *text, const KV *vars);

#endif /* THEME_SELECTOR_TEMPLATE_H */
