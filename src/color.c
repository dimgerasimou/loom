/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "color.h"
#include "utils.h"

static bool         is_format(const char *name);
static bool         parse_unit(const char *s, double *out);
static bool         unit_arg(const char *arg, const KV *vars, double *out);
static unsigned int channel(double v);
static char        *format(const Color *c, const char *name);
static char        *errorf(const char *fmt, ...);

static const char *const formats[] = {
	"hex", "hexa", "raw", "rawa", "argb", "rgb", "rgba", nullptr
};

static bool
is_format(const char *name)
{
	for (size_t i = 0; formats[i]; i++)
		if (strcmp(formats[i], name) == 0)
			return true;
	return false;
}

bool
color_parse(const char *s, Color *c)
{
	unsigned int v[4] = { 0, 0, 0, 255 };
	size_t len, i;

	if (*s == '#')
		s++;

	len = strlen(s);
	if (len != 6 && len != 8)
		return false;
	for (i = 0; i < len; i++)
		if (!isxdigit((unsigned char)s[i]))
			return false;

	for (i = 0; i < len / 2; i++) {
		char pair[3] = { s[i * 2], s[i * 2 + 1], '\0' };

		v[i] = (unsigned int)strtoul(pair, nullptr, 16);
	}

	c->r = v[0];
	c->g = v[1];
	c->b = v[2];
	c->a = v[3] / 255.0;
	return true;
}

static bool
parse_unit(const char *s, double *out)
{
	char *end;
	double v;

	if (!s || !*s)
		return false;

	v = strtod(s, &end);
	if (*end || v < 0.0 || v > 1.0)
		return false;

	*out = v;
	return true;
}

static bool
unit_arg(const char *arg, const KV *vars, double *out)
{
	const char *val;

	if (parse_unit(arg, out))
		return true;

	return arg && vars && (val = kv_get(vars, arg)) && parse_unit(val, out);
}

static unsigned int
channel(double v)
{
	if (v < 0.0)
		return 0;
	if (v > 255.0)
		return 255;
	return (unsigned int)(v + 0.5);
}

void
color_mix(Color *c, const Color *with, double amount)
{
	c->r += (with->r - c->r) * amount;
	c->g += (with->g - c->g) * amount;
	c->b += (with->b - c->b) * amount;
}

static char *
format(const Color *c, const char *name)
{
	char buf[64];
	unsigned int r = channel(c->r), g = channel(c->g), b = channel(c->b);
	unsigned int a = channel(c->a * 255.0);

	if (strcmp(name, "hex") == 0)
		snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
	else if (strcmp(name, "hexa") == 0)
		snprintf(buf, sizeof(buf), "#%02x%02x%02x%02x", r, g, b, a);
	else if (strcmp(name, "raw") == 0)
		snprintf(buf, sizeof(buf), "%02x%02x%02x", r, g, b);
	else if (strcmp(name, "rawa") == 0)
		snprintf(buf, sizeof(buf), "%02x%02x%02x%02x", r, g, b, a);
	else if (strcmp(name, "argb") == 0)
		snprintf(buf, sizeof(buf), "0x%02X%02X%02X%02X", a, r, g, b);
	else if (strcmp(name, "rgb") == 0)
		snprintf(buf, sizeof(buf), "%u,%u,%u", r, g, b);
	else
		snprintf(buf, sizeof(buf), "rgba(%u, %u, %u, %.2g)", r, g, b, c->a);

	return estrdup(buf);
}

char *
color_hex(const Color *c)
{
	return format(c, c->a < 1.0 ? "hexa" : "hex");
}

static char *
errorf(const char *fmt, ...)
{
	char buf[256];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);

	return estrdup(buf);
}

char *
color_filter(const char *value, const char *filters, const KV *vars,
             char **err)
{
	static const Color black = { 0, 0, 0, 1 }, white = { 255, 255, 255, 1 };
	char *copy, *tok, *saveptr, *out = nullptr;
	Color c;

	*err = nullptr;

	if (!color_parse(value, &c)) {
		*err = errorf("'%s' is not a colour", value);
		return nullptr;
	}

	copy = estrdup(filters);
	for (tok = strtok_r(copy, "|", &saveptr); tok && !*err;
	     tok = strtok_r(nullptr, "|", &saveptr)) {
		char *arg = strchr(tok, ':');
		double amount;

		if (arg)
			*arg++ = '\0';

		if (out) {
			*err = errorf("'%s' comes after a format; a format must be last", tok);
		} else if (strcmp(tok, "alpha") == 0) {
			if (!unit_arg(arg, vars, &c.a))
				*err = errorf("alpha needs a value from 0 to 1, or a variable that holds one");
		} else if (strcmp(tok, "darken") == 0 || strcmp(tok, "lighten") == 0) {
			if (unit_arg(arg, vars, &amount))
				color_mix(&c, tok[0] == 'd' ? &black : &white, amount);
			else
				*err = errorf("%s needs a value from 0 to 1, or a variable that holds one", tok);
		} else if (strcmp(tok, "mix") == 0) {
			char *other = arg, *amt = arg ? strchr(arg, ':') : nullptr;
			const char *otherval;
			Color with;

			if (amt)
				*amt++ = '\0';
			if (!other || !unit_arg(amt, vars, &amount))
				*err = errorf("mix needs a variable and a value from 0 to 1, e.g. mix:bg:0.2");
			else if (!(otherval = kv_get(vars, other)))
				*err = errorf("mix: %s is not set", other);
			else if (!color_parse(otherval, &with))
				*err = errorf("mix: %s ('%s') is not a colour", other, otherval);
			else
				color_mix(&c, &with, amount);
		} else if (!is_format(tok)) {
			*err = errorf("unknown filter '%s'", tok);
		} else if (arg && !unit_arg(arg, vars, &c.a)) {
			*err = errorf("%s: alpha needs a value from 0 to 1", tok);
		} else {
			out = format(&c, tok);
		}
	}
	free(copy);

	if (*err) {
		free(out);
		return nullptr;
	}

	if (!out)
		out = color_hex(&c);

	return out;
}
