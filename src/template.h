/* See LICENSE file for copyright and license details. */

#pragma once

#include "kv.h"

/*
 * Substitutes every "@NAME@" occurrence found in text with vars' value for
 * NAME. A NAME not present in vars is left untouched, "@" included. Macro
 * names never cross a newline, so a stray unmatched '@' can't swallow the
 * rest of the file looking for its pair.
 *
 * "@NAME|filters@" passes the value through color_filter() (see color.h);
 * a value or filter it rejects is fatal, since nothing has been written
 * yet at any point substitution runs.
 *
 * Returns a newly malloc'd, NUL-terminated string; caller frees it.
 */
char *template_substitute(const char *text, const KV *vars);

/*
 * As template_substitute(), but if missing is non-NULL it is set to a
 * newly malloc'd copy of the first macro name that had no value (or NULL
 * if every macro resolved). Callers that write the result to a live
 * config file use this to refuse the write instead of shipping a literal
 * "@NAME@" into something that has to parse as a color, font, or number.
 */
char *template_substitute_check(const char *text, const KV *vars,
                                 char **missing);

/*
 * Returns a newly malloc'd copy of the first "@NAME@" still present in
 * text, or NULL if there are none. Run over already-substituted output it
 * catches macros that leaked in through a module *value* (a module may
 * reference a variable defined later, which merge_expanded leaves as
 * literal text) rather than straight from the template.
 */
char *template_find_macro(const char *text);

