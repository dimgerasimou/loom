/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

/*
 * Runs cmd, split on spaces, with "-p prompt" added, writes items to its
 * stdin one per line and returns the line it printed, newly allocated.
 * Returns nullptr if nothing was picked or the menu could not run.
 */
char *menu_pick(const char *cmd, char *const *items, size_t n, const char *prompt);
