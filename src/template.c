/* See LICENSE file for copyright and license details. */

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "buf.h"
#include "color.h"
#include "template.h"
#include "utils.h"

static constexpr size_t MACRO_NAME_MAX = 128;

static bool scan_macro(const char *text, size_t n, size_t i,
                       char name[static MACRO_NAME_MAX],
                       char filters[static MACRO_NAME_MAX], size_t *end);
static bool has_macro(const char *text);
static char *expand(const char *text, const KV *vars, bool lazy, char **missing);

/* Reads the macro starting at text[i], if there is one; *end is its
 * closing '@'. */
static bool
scan_macro(const char *text, size_t n, size_t i, char name[static MACRO_NAME_MAX],
           char filters[static MACRO_NAME_MAX], size_t *end)
{
	size_t j, k, namelen, flen;

	if (text[i] != '@')
		return false;

	j = i + 1;
	while (j < n && (isalnum((unsigned char)text[j]) || text[j] == '_'))
		j++;
	namelen = j - (i + 1);

	k = j;
	if (k < n && text[k] == '|')
		while (k < n && (isalnum((unsigned char)text[k]) || text[k] == '_' ||
		                 text[k] == '|' || text[k] == ':' || text[k] == '.'))
			k++;

	if (!namelen || k >= n || text[k] != '@' || namelen >= MACRO_NAME_MAX)
		return false;

	flen = k > j ? k - j - 1 : 0;
	if (flen >= MACRO_NAME_MAX)
		return false;

	memcpy(name, &text[i + 1], namelen);
	name[namelen] = '\0';
	memcpy(filters, &text[j + 1], flen);
	filters[flen] = '\0';

	*end = k;
	return true;
}

static bool
has_macro(const char *text)
{
	char *name = template_find_macro(text);

	free(name);
	return name != nullptr;
}

/* lazy leaves a macro alone, instead of failing, when its variable is not
 * set, is not resolved itself yet, or fails a filter. */
static char *
expand(const char *text, const KV *vars, bool lazy, char **missing)
{
	Buf out;
	size_t i, n;

	if (missing)
		*missing = nullptr;

	buf_init(&out);
	n = strlen(text);
	i = 0;

	while (i < n) {
		char name[MACRO_NAME_MAX], filters[MACRO_NAME_MAX];
		const char *val;
		size_t end;

		if (!scan_macro(text, n, i, name, filters, &end)) {
			buf_append(&out, &text[i], 1);
			i++;
			continue;
		}

		val = kv_get(vars, name);
		if (val && lazy && has_macro(val))
			val = nullptr;

		if (val && *filters) {
			char *err, *filtered = color_filter(val, filters, vars, &err);

			if (filtered) {
				buf_append(&out, filtered, strlen(filtered));
				free(filtered);
			} else if (lazy) {
				buf_append(&out, &text[i], end - i + 1);
				free(err);
			} else {
				die("@%s|%s@: %s; nothing was changed", name, filters, err);
			}
		} else if (val) {
			buf_append(&out, val, strlen(val));
		} else {
			buf_append(&out, &text[i], end - i + 1);
			if (missing && !*missing)
				*missing = estrdup(name);
		}

		i = end + 1;
	}

	buf_append(&out, "\0", 1);
	return out.data;
}

char *
template_substitute_check(const char *text, const KV *vars, char **missing)
{
	return expand(text, vars, false, missing);
}

char *
template_substitute(const char *text, const KV *vars)
{
	return expand(text, vars, false, nullptr);
}

void
template_resolve(KV *vars)
{
	bool changed = true;

	/* each pass resolves at least one more level of references */
	for (size_t pass = 0; changed && pass <= vars->len; pass++) {
		changed = false;
		for (size_t i = 0; i < vars->len; i++) {
			char *val;

			if (!has_macro(vars->items[i].val))
				continue;

			val = expand(vars->items[i].val, vars, true, nullptr);
			if (strcmp(val, vars->items[i].val) != 0) {
				free(vars->items[i].val);
				vars->items[i].val = val;
				changed = true;
			} else {
				free(val);
			}
		}
	}
}

char *
template_find_macro(const char *text)
{
	size_t i, n;

	n = strlen(text);

	for (i = 0; i < n; i++) {
		char name[MACRO_NAME_MAX], filters[MACRO_NAME_MAX];
		size_t end;

		if (scan_macro(text, n, i, name, filters, &end))
			return estrdup(name);
	}

	return nullptr;
}
