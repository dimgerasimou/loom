/* See LICENSE file for copyright and license details. */

#pragma once

#include "kv.h"

/*
 * Runs value through a '|'-separated chain of colour filters, e.g.
 * "alpha:0.85|rgba" or "mix:BG:0.2|hex". value must be a colour written
 * as #rrggbb, #rrggbbaa, rrggbb or rrggbbaa. Adjustments (alpha, darken,
 * lighten, mix) change the colour; a format (hex, hexa, raw, rawa, argb,
 * rgb, rgba) must come last. Without one the result is #rrggbb, or
 * #rrggbbaa when the colour is not opaque. mix looks its other colour up
 * in vars.
 *
 * Returns a newly malloc'd string, or nullptr with *err set to a newly
 * malloc'd message.
 */
[[nodiscard]] char *color_filter(const char *value, const char *filters,
                                 const KV *vars, char **err);
