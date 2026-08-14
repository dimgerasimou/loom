/* See LICENSE file for copyright and license details. */

#include <ctype.h>
#include <string.h>

#include "buf.h"
#include "template.h"
#include "utils.h"

#define MACRO_NAME_MAX 128

/*
 * If a well-formed "@NAME@" starts at text[i], copies NAME into name,
 * stores the index of its closing '@' in *end, and returns 1. Otherwise
 * returns 0 and leaves both untouched.
 */
static int
scan_macro(const char *text, size_t n, size_t i, char *name, size_t namesz,
           size_t *end)
{
	size_t j, namelen;

	if (text[i] != '@')
		return 0;

	j = i + 1;
	while (j < n && text[j] != '\n' && text[j] != '@' &&
	       (isalnum((unsigned char)text[j]) || text[j] == '_'))
		j++;

	/* empty name, or no closing '@' on this line: not a macro */
	if (j == i + 1 || j >= n || text[j] != '@')
		return 0;

	namelen = j - (i + 1);
	if (namelen >= namesz)
		namelen = namesz - 1;
	memcpy(name, &text[i + 1], namelen);
	name[namelen] = '\0';

	*end = j;
	return 1;
}

char *
template_substitute_check(const char *text, const KV *vars, char **missing)
{
	Buf out;
	size_t i, n;

	if (missing)
		*missing = NULL;

	buf_init(&out);
	n = strlen(text);
	i = 0;

	while (i < n) {
		char name[MACRO_NAME_MAX];
		const char *val;
		size_t end;

		if (!scan_macro(text, n, i, name, sizeof(name), &end)) {
			buf_append(&out, &text[i], 1);
			i++;
			continue;
		}

		val = kv_get(vars, name);
		if (val) {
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
	return template_substitute_check(text, vars, NULL);
}

char *
template_find_macro(const char *text)
{
	size_t i, n;

	n = strlen(text);

	for (i = 0; i < n; i++) {
		char name[MACRO_NAME_MAX];
		size_t end;

		if (scan_macro(text, n, i, name, sizeof(name), &end))
			return estrdup(name);
	}

	return NULL;
}
