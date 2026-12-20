/* See LICENSE file for copyright and license details. */

#pragma once

#include "kv.h"

/*
 * Replaces every "@NAME@" in text with its value in vars, and every
 * "@NAME|filters@" with the value run through color_filter(). A NAME not
 * in vars is left as it is. A macro never spans lines. Dies if a filter
 * fails.
 *
 * Returns a newly allocated string.
 */
char *template_substitute(const char *text, const KV *vars);

/* Like template_substitute(), and sets *missing to the first NAME that
 * had no value, newly allocated, or nullptr. */
char *template_substitute_check(const char *text, const KV *vars,
                                char **missing);

/* Returns the first NAME of a macro left in text, newly allocated, or
 * nullptr. */
char *template_find_macro(const char *text);

/*
 * Resolves the macros in the values of vars against vars itself, in any
 * order: a value may refer to a variable set before or after it. A macro
 * that can't be resolved (unset, a cycle, a failing filter) is left as
 * it is, for the render to report.
 */
void template_resolve(KV *vars);
