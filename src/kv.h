/* See LICENSE file for copyright and license details. */

#ifndef THEME_SELECTOR_KV_H
#define THEME_SELECTOR_KV_H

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

/* Sets key to val, overwriting any existing entry. Both are copied. */
void        kv_set(KV *kv, const char *key, const char *val);

/* Returns the value for key, or NULL if not present. */
const char *kv_get(const KV *kv, const char *key);

/* Copies every entry of src into dst, overwriting on collision. */
void        kv_merge(KV *dst, const KV *src);

#endif /* THEME_SELECTOR_KV_H */
