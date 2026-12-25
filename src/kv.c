/* See LICENSE file for copyright and license details. */

#include <stdlib.h>
#include <string.h>

#include "kv.h"
#include "utils.h"

static constexpr size_t KV_INITIAL_CAP = 16;

static void kv_grow(KV *kv);

static void
kv_grow(KV *kv)
{
	size_t newcap;

	if (kv->len < kv->cap)
		return;

	newcap = kv->cap ? kv->cap * 2 : KV_INITIAL_CAP;
	kv->items = erealloc(kv->items, newcap * sizeof(*kv->items));
	kv->cap = newcap;
}

KV *
kv_create(void)
{
	return ecalloc(1, sizeof(KV));
}

void
kv_free(KV *kv)
{
	size_t i;

	if (!kv)
		return;

	for (i = 0; i < kv->len; i++) {
		free(kv->items[i].key);
		free(kv->items[i].val);
	}
	free(kv->items);
	free(kv);
}

KV *
kv_copy(const KV *kv)
{
	KV *copy = kv_create();

	for (size_t i = 0; i < kv->len; i++)
		kv_set(copy, kv->items[i].key, kv->items[i].val);
	return copy;
}

void
kv_set(KV *kv, const char *key, const char *val)
{
	size_t i;

	for (i = 0; i < kv->len; i++) {
		if (strcmp(kv->items[i].key, key) == 0) {
			char *newval = estrdup(val);

			free(kv->items[i].val);
			kv->items[i].val = newval;
			return;
		}
	}

	kv_grow(kv);
	kv->items[kv->len].key = estrdup(key);
	kv->items[kv->len].val = estrdup(val);
	kv->len++;
}

const char *
kv_get(const KV *kv, const char *key)
{
	size_t i;

	for (i = 0; i < kv->len; i++)
		if (strcmp(kv->items[i].key, key) == 0)
			return kv->items[i].val;

	return nullptr;
}
