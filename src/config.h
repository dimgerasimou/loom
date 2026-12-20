/* See LICENSE file for copyright and license details. */

#pragma once

#include "ini.h"
#include "kv.h"

/*
 * Reads <config>/config.ini, warning about sections and keys loom doesn't
 * know. A missing file is an empty config.
 */
Ini *config_load(const char *config_root);

/* <state>/state.ini: the choices made with commands. */
KV  *state_load(void);
void state_save(const KV *state);
