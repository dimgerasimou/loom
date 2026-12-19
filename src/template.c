/* See LICENSE file for copyright and license details. */

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "buf.h"
#include "color.h"
#include "template.h"
#include "utils.h"

static constexpr size_t MACRO_NAME_MAX = 128;

/*
 * If a well-formed "@NAME@" or "@NAME|filters@" starts at text[i], copies
 * NAME into name and the filters (or "") into filters, stores the index of
 * its closing '@' in *end, and returns true.
 */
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

	/* empty name, or no closing '@' on this line: not a macro */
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

char *
template_substitute_check(const char *text, const KV *vars, char **missing)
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
		if (val && *filters) {
			char *err, *filtered = color_filter(val, filters, vars, &err);

			if (!filtered)
				die("@%s|%s@: %s; nothing was changed", name, filters, err);
			buf_append(&out, filtered, strlen(filtered));
			free(filtered);
		} else if (val) {
			buf_append(&out, val, strlen(val));
		} else {
			buf_append(&out, &text[i], end - i + 1); /* leave "@name@" as-is */
			if (missing && !*missing)
				*missing = estrdup(name);
		}

		i = end + 1;
	}

	buf_append(&out, "\0", 1);
	return out.data;
}

char *
template_substitute(const char *text, const KV *vars)
{
	return template_substitute_check(text, vars, nullptr);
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
