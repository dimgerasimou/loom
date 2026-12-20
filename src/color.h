/* See LICENSE file for copyright and license details. */

#pragma once

#include "kv.h"

typedef struct {
	double r, g, b; /* 0 to 255 */
	double a;       /* 0 to 1 */
} Color;

/* Parses #rrggbb, #rrggbbaa, rrggbb or rrggbbaa. */
bool color_parse(const char *s, Color *c);

/* Moves c toward with by amount, from 0 to 1. Alpha is kept. */
void color_mix(Color *c, const Color *with, double amount);

/* Returns c as #rrggbb, or #rrggbbaa if it isn't opaque, newly allocated. */
char *color_hex(const Color *c);

/*
 * Runs value through a '|'-separated chain of colour filters, e.g.
 * "alpha:0.85|rgba" or "mix:BG:0.2|hex". value must be a colour written
 * as #rrggbb, #rrggbbaa, rrggbb or rrggbbaa. Adjustments (alpha, darken,
 * lighten, mix) change the colour; a format (hex, hexa, raw, rawa, argb,
 * rgb, rgba) must come last. Without one the result is #rrggbb, or
 * #rrggbbaa when the colour is not opaque. mix looks its other colour up
 * in vars, and an amount that isn't a number is the name of a variable
 * that holds one, e.g. "rgba:opacity".
 *
 * Returns a newly malloc'd string, or nullptr with *err set to a newly
 * malloc'd message.
 */
[[nodiscard]] char *color_filter(const char *value, const char *filters,
                                 const KV *vars, char **err);
