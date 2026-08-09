/* See LICENSE file for copyright and license details. */

#include <ctype.h>
#include <string.h>

#include "buf.h"
#include "template.h"

#define MACRO_NAME_MAX 128

char *
template_substitute(const char *text, const KV *vars)
{
	Buf out;
	size_t i, j, n;

	buf_init(&out);
	n = strlen(text);
	i = 0;

	while (i < n) {
		size_t namelen;
		char name[MACRO_NAME_MAX];
		const char *val;

		if (text[i] != '@') {
			buf_append(&out, &text[i], 1);
			i++;
			continue;
		}

		j = i + 1;
		while (j < n && text[j] != '\n' && text[j] != '@' &&
		       (isalnum((unsigned char)text[j]) || text[j] == '_'))
			j++;

		if (j == i + 1 || j >= n || text[j] != '@') {
			/* empty name, or no closing '@' on this line: literal '@' */
			buf_append(&out, &text[i], 1);
			i++;
			continue;
		}

		namelen = j - (i + 1);
		if (namelen >= sizeof(name))
			namelen = sizeof(name) - 1;
		memcpy(name, &text[i + 1], namelen);
		name[namelen] = '\0';

		val = kv_get(vars, name);
		if (val)
			buf_append(&out, val, strlen(val));
		else
			buf_append(&out, &text[i], j - i + 1); /* leave "@name@" as-is */

		i = j + 1;
	}

	buf_append(&out, "\0", 1);
	return out.data;
}
