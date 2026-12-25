/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>

typedef struct {
	char *key;
	char *val;
} KVPair;

typedef struct {
	KVPair *items;
	size_t  len;
	size_t  cap;
} KV;

KV         *kv_create(void);
void        kv_free(KV *kv);
KV         *kv_copy(const KV *kv);

/* Sets key to val, overwriting any existing entry. Both are copied. */
void        kv_set(KV *kv, const char *key, const char *val);

/* Returns the value for key, or nullptr. */
const char *kv_get(const KV *kv, const char *key);

