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
