/* See LICENSE file for copyright and license details. */

#pragma once

#include "kv.h"

/*
 * Loads "KEY = value" lines from path, or from its output if it is
 * executable. Returns nullptr (after warning) if it can't be read, or if
 * it exits non-zero: a generator that failed is not an empty one, and
 * callers must abort the apply.
 */
[[nodiscard]] KV *load_kv_source(const char *path);
