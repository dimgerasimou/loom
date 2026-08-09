# theme-selector

A generic, config-driven theme-switching engine with no built-in knowledge
of any specific application. Everything - which apps get themed, what
their config files look like, how they get reloaded, where colors come
from - is plain text that you write yourself, so the setup is portable
across machines and editable without touching this repo or recompiling.

This repo is just **the engine** (`src/`): a small C binary that resolves
a theme (a palette + a style + optional overrides) into a set of named
variables per app, renders every enabled app's template(s) against its
own set, and runs each app's reload command. It knows nothing about dwm,
kitty, pywal, or any other app - just the four file kinds below. There is
no bundled config; the examples in this README are the starting point for
writing your own.

## How it fits together

```
~/.config/theme-selector/       the engine's own config
├── palettes/<name>/            one variable-set source per app, plus an optional shared one
│   ├── common                  KEY = value lines, or an executable that prints them - seen by every app
│   └── <app>                   same mechanism, only merged in when rendering that one app
├── styles/<name>/               same layout as palettes - the other composable axis
│   ├── common
│   └── <app>
├── themes/<name>.conf           palette=, style=, apps=, then literal overrides
├── apps/<name>.conf             enabled=, reload=, one or more [file] blocks
└── scripts/...                  helper scripts a reload= line can call

~/.config/dunst/                 an actually-themed app's own directory
├── dunstrc                      real, live config dunst reads
└── dunstrc.template              <- you edit this one; @NAME@ macros
```

**Templates are not kept under `~/.config/theme-selector`.** They live
right next to the real file they become, e.g. `~/.config/dunst/
dunstrc.template` beside `~/.config/dunst/dunstrc` - see **The
co-location convention** below. This is the part that matters for
future-proofing: apps get added, removed, or restructured over time, and
none of that should ever touch this program's source or its own config
directory.

**Palettes and styles** are identical in mechanism: both are directories of
named variable-set sources, one file per app plus an optional `common` file
for variables every app should see. Each individual file works the same way
whether it's under a palette or a style: if it's executable, it's run and
its stdout parsed as `KEY = value`; otherwise the file itself is parsed
directly. This is how a palette can be generated dynamically instead of
hand-written - e.g. a `palettes/pywal/common` script that runs `wal` and
prints its result in that format. The engine doesn't know pywal exists; it
just runs the file and reads lines back.

When rendering app `dunst`, the engine builds that app's variable set by
merging, in order (later wins on collision):

1. `styles/<style>/common`
2. `styles/<style>/dunst`
3. `palettes/<palette>/common`
4. `palettes/<palette>/dunst`
5. the theme's own literal overrides

All four files are optional - an app with nothing app-specific to say just
has no file for it, and inherits whatever `common` provides.

A hand-written palette, `~/.config/theme-selector/palettes/nord/common`:

```
BACKGROUND = #2e3440
FOREGROUND = #d8dee9
```

with an accent color only `dunst` cares about in
`~/.config/theme-selector/palettes/nord/dunst`:

```
ACCENT = #88c0d0
```

A generated one, `~/.config/theme-selector/palettes/pywal/common` (executable):

```sh
#!/bin/sh
wal -i "$1" -n -q -o /dev/null
. "$HOME/.cache/wal/colors.sh"
printf 'BACKGROUND = %s\n' "$background"
printf 'FOREGROUND = %s\n' "$foreground"
printf 'ACCENT     = %s\n' "$color4"
```

A style is the same mechanism, used for the other axis (layout, not
color) - `~/.config/theme-selector/styles/rounded/common`:

```
CORNER_RADIUS = 12
GAPPX         = 10
ANIMATIONS    = 1
STYLE         = rounded
```

with dunst wanting a smaller radius than everything else, in
`~/.config/theme-selector/styles/rounded/dunst`:

```
CORNER_RADIUS = 8
```

**A theme** picks one palette and one style, then applies its own
overrides on top - always the last, highest-priority layer,
`~/.config/theme-selector/themes/nord-rounded.conf`:

```
palette = nord
style   = rounded
GAPPX   = 0        # optional: wins over both palette and style
```

**An app** declares what to render and how to reload it,
`~/.config/theme-selector/apps/dunst.conf`:

```
enabled = yes
reload  = systemctl --user restart dunst.service

[file]
template = ~/.config/dunst/dunstrc.template
target   = ~/.config/dunst/dunstrc
```

`template`, `target`, and `reload` are all macro-substituted before use -
that's what lets a template *path* depend on a theme variable (see **The
co-location convention**), and `reload` is handed to `sh -c` verbatim, so
anything more involved than a one-liner (e.g. "only restart if running,
wait for the old process to actually die") is just a plain script
referenced from there - never logic in the binary.

Full file-format reference: `man theme-selector` (or `docs/theme-selector.1`).

## The co-location convention

Put every template next to the real file it becomes, named `<realname>.template`:

```
~/.config/dunst/dunstrc.template  ->  target ~/.config/dunst/dunstrc
```

With the app above configured, `~/.config/dunst/dunstrc.template` might read:

```
frame_color = "@BACKGROUND@"
font        = "monospace @ACCENT@"
```

Open `~/.config/dunst/`, see both files sitting right there, edit the
template. Nothing under `~/.config/theme-selector/` needs to change, and
this repo isn't involved at all past building the binary.

When one target needs a different template per style or palette (e.g. a
compositor's rounded-vs-square corner config), embed the macro in the
*filename*, still co-located, still just two files sitting next to their
one shared target:

```
~/.config/picom/include/global-appearance.conf.@STYLE@.template
  -> target ~/.config/picom/include/global-appearance.conf
```

resolves to `global-appearance.conf.rounded.template` or
`global-appearance.conf.square.template` depending on the active theme's
`STYLE` variable (set that in every style's `common` file for this to
work - see the `rounded` example above).

## Usage

```
theme-selector                    # dmenu-pick a theme and apply it
theme-selector <name>             # apply a theme directly, no prompt
theme-selector --list             # list configured theme names
theme-selector --current          # print the currently active theme
theme-selector --config <dir>     # use a different config directory
theme-selector wallpaper [args]   # pick a wallpaper, then re-apply the
                                   # current theme (regenerates a
                                   # wallpaper-derived palette; a no-op
                                   # for a static one)
```

Set `MENUCMD` to use a menu other than dmenu, matching `wallpaper-select`'s
convention (e.g. `MENUCMD="rofi -dmenu" theme-selector`).

`theme-selector wallpaper` is a thin wrapper around `wallpaper-select` (from
the `binaries` repo) - it doesn't duplicate wallpaper picking/conversion,
it just re-applies the current theme afterwards.

## Setting up a theme from scratch

Nothing ships pre-configured, so a first setup looks like:

1. Create the config directory: `mkdir -p ~/.config/theme-selector/{palettes/<name>,styles/<name>,themes,apps}`.
2. Add a `common` file under each (`palettes/<name>/common`,
   `styles/<name>/common`) - see the `nord` and `rounded` examples above.
3. Add a theme that combines them (`themes/<name>.conf`).
4. For each app you want themed: write `<realfile>.template` next to its
   real config, with `@NAME@` placeholders for whatever palette/style
   variables you used, then add `apps/<app>.conf` pointing `template =`
   and `target =` at the two files, plus a `reload =` command. If that app
   needs colors or layout values no other app should see, add
   `palettes/<name>/<app>` and/or `styles/<name>/<app>` - both optional.
5. Run `theme-selector <name>` to render every configured app's
   template(s) and reload it.

Because palettes and styles are independent, most later additions are
either a new palette (new colors, same layout) or a new style (new
layout, same colors) - not a whole new theme. And because each app only
sees `common` plus its own file, adding an app-specific override never
risks leaking into another app's variable set. See `man theme-selector`
for the full key reference.

## Dependencies

- `dmenu` (or a compatible menu via `MENUCMD`)
- `wallpaper-select`, for the `wallpaper` subcommand - only needed if you
  write a wallpaper-derived palette script
- [`python-pywal`](https://archlinux.org/packages/extra/any/python-pywal/)
  (provides `wal`), only needed if you write a pywal-backed palette script
  like the one above - the engine itself has no pywal dependency at all

## Installation

```sh
make install
```

Installs the `theme-selector` binary and man page to `$PREFIX` (default
`$HOME/.local`; override `PREFIX`/`DESTDIR` as usual). It does not create
or seed any config - see **Setting up a theme from scratch** above.

`make uninstall` removes the binary and man page; your config under
`~/.config/theme-selector` (and any app templates) is untouched.

```sh
make debug   # AddressSanitizer/UBSan build, for development
```

## Keybinding Example (dwm)

```c
static const char *themeselect[]     = { "theme-selector", NULL };
static const char *themewallpaper[]  = { "theme-selector", "wallpaper", "-c", "-l", "10", NULL };

static Key keys[] = {
    /* ... */
    { MODKEY,             XK_t,     spawn, {.v = themeselect} },
    { MODKEY|ShiftMask,   XK_w,     spawn, {.v = themewallpaper} },
};
```

## License

See LICENSE file for license information.
