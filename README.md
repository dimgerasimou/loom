# Loom

A generic, config-driven theme-switching engine with no built-in knowledge
of any specific application. Everything - which apps get themed, what
their config files look like, how they get reloaded, where colors come
from - is plain text that you write yourself, so the setup is portable
across machines and editable without touching this repo or recompiling.

This repo is just **the engine** (`src/`): a small C binary that resolves
a theme (any number of selected modules, plus optional literal
overrides) into a set of named variables per app, renders every enabled
app's template(s) against its own set, and runs each app's reload
command. It knows nothing about dwm, kitty, pywal, or any other app -
just the module/theme/app file kinds below. There is no bundled config;
the examples in this README are the starting point for writing your own.

## How it fits together

```
~/.config/loom/       the engine's own config
├── modules/<type>/<name>/       one variable-set source per app, plus an optional shared one
│   ├── common                  KEY = value lines, or an executable that prints them - seen by every app
│   └── <app>                   same mechanism, only merged in when rendering that one app
├── themes/<name>.conf           module selections (any key matching a modules/<type> dir), apps=, then literal overrides
├── apps/<name>.conf             enabled=, reload=, one or more [file] blocks
└── scripts/...                  helper scripts a reload= line can call

~/.config/dunst/                 an actually-themed app's own directory
├── dunstrc                      real, live config dunst reads
└── dunstrc.template              <- you edit this one; @NAME@ macros
```

**Templates are not kept under `~/.config/loom`.** They live
right next to the real file they become, e.g. `~/.config/dunst/
dunstrc.template` beside `~/.config/dunst/dunstrc` - see **The
co-location convention** below. This is the part that matters for
future-proofing: apps get added, removed, or restructured over time, and
none of that should ever touch this program's source or its own config
directory.

**Modules** are the composable axes of a theme - color, layout, bar
appearance, wallpaper choice, or anything else you want to be able to
swap independently. A module *type* is nothing more than a directory
name under `modules/`; the engine has no built-in idea of "palette" or
"style" - it just notices which directories exist, so you can have as
many types as you want (`modules/palette`, `modules/style`,
`modules/bar-style`, `modules/opacity`, ...). Within a type, each
*preset* is a directory of named variable-set sources, one file per app
plus an optional `common` file for variables every app should see. Every
individual file works the same way regardless of type or preset: if it's
executable, it's run and its stdout parsed as `KEY = value`; otherwise
the file itself is parsed directly. This is how a palette can be
generated dynamically instead of hand-written - e.g. a
`modules/palette/pywal/common` script that runs `wal` and prints its
result in that format. The engine doesn't know pywal, or "palette",
exists; it just runs the file and reads lines back.

A theme selects a preset for a module type by writing `<type> =
<preset>` in `themes/<name>.conf`. A key is recognized as a module
selection exactly when `modules/<key>/` exists as a directory; anything
else is a literal override. When rendering app `dunst`, the engine
builds that app's variable set by merging, in the order the module
selections were *written in the theme file* (later wins on collision):

1. `modules/<type-1>/<preset-1>/common`, then `modules/<type-1>/<preset-1>/dunst`
2. `modules/<type-2>/<preset-2>/common`, then `modules/<type-2>/<preset-2>/dunst`
3. ...one such pair per selected module, in the order they appear in the theme file...
4. the theme's own literal overrides - always last, always win

Every file in every pair is optional - an app with nothing to say for a
given module just has no file for it, and inherits whatever `common`
provides. A theme is free to select as many or as few module types as it
wants; a type it doesn't mention just contributes no variables.

A value in any of these files (module or theme override) can itself use
`@NAME@` to reference a variable already set - by an earlier line in the
same file, or by a module merged earlier - the same macro syntax
templates use (see **The co-location convention** below). So a palette
can define one color in terms of another already above it, and a later
module (a style, say) can build on a color an earlier one (the palette)
set:

```
# modules/palette/nord/common
BACKGROUND = #2e3440
ACCENT     = @BACKGROUND@   # same file, defined above

# modules/style/rounded/common - merged after palette in the theme file
BORDER     = @ACCENT@       # another module's variable
```

A reference to a variable that isn't set yet - later in the file, or by a
module merged later - is left as literal `@NAME@` text; there's no
multi-pass resolution, so define before use.

A hand-written palette, `~/.config/loom/modules/palette/nord/common`:

```
BACKGROUND = #2e3440
FOREGROUND = #d8dee9
```

with an accent color only `dunst` cares about in
`~/.config/loom/modules/palette/nord/dunst`:

```
ACCENT = #88c0d0
```

A generated one, `~/.config/loom/modules/palette/pywal/common` (executable):

```sh
#!/bin/sh
wal -i "$1" -n -q -o /dev/null
. "$HOME/.cache/wal/colors.sh"
printf 'BACKGROUND = %s\n' "$background"
printf 'FOREGROUND = %s\n' "$foreground"
printf 'ACCENT     = %s\n' "$color4"
```

A style is the same mechanism, used for a different axis (layout, not
color) - `~/.config/loom/modules/style/rounded/common`:

```
CORNER_RADIUS = 12
GAPPX         = 10
ANIMATIONS    = 1
STYLE         = rounded
```

with dunst wanting a smaller radius than everything else, in
`~/.config/loom/modules/style/rounded/dunst`:

```
CORNER_RADIUS = 8
```

Nothing limits you to just those two - any directory name under
`modules/` becomes a selectable axis. A third one, controlling which bar
layout gets used, `~/.config/loom/modules/bar-style/minimal/common`:

```
BAR_HEIGHT = 20
```

**A theme** selects a preset per module type it cares about - the order
they're written in sets merge priority - then applies its own overrides
on top, always the last, highest-priority layer,
`~/.config/loom/themes/nord-rounded.conf`:

```
palette   = nord
style     = rounded
bar-style = minimal
GAPPX     = 0        # optional: wins over every module
```

**An app** declares what to render and how to reload it,
`~/.config/loom/apps/dunst.conf`:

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

Full file-format reference: `man loom` (or `docs/loom.1`).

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
template. Nothing under `~/.config/loom/` needs to change, and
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
loom                            # dmenu-pick a theme and apply it
loom <name>                     # apply a theme directly, no prompt
loom --list                     # list configured theme names
loom --current                  # print the currently active theme
loom --config <dir>             # use a different config directory
loom wallpaper [args]           # pick a wallpaper, then re-apply the
                                   # current theme (regenerates a
                                   # wallpaper-derived module; a no-op
                                   # for a static one)
loom module list [type]         # list module types, or presets under one
loom module current [type]      # print the current theme's active preset(s)
loom module set <type> <name>   # one-shot: re-apply the current theme
                                   # with <type> swapped to <name>; not
                                   # persisted, next apply reverts
```

Set `MENUCMD` to use a menu other than dmenu, matching `wallpaper-select`'s
convention (e.g. `MENUCMD="rofi -dmenu" loom`).

`loom wallpaper` is a thin wrapper around `wallpaper-select` (from
the `binaries` repo) - it doesn't duplicate wallpaper picking/conversion,
it just re-applies the current theme afterwards.

## Setting up a theme from scratch

Nothing ships pre-configured, so a first setup looks like:

1. Create the config directory: `mkdir -p ~/.config/loom/{modules/palette/<name>,modules/style/<name>,themes,apps}`
   (or whatever module types you want - each is just `modules/<type>/<name>`).
2. Add a `common` file under each (`modules/palette/<name>/common`,
   `modules/style/<name>/common`) - see the `nord` and `rounded` examples above.
3. Add a theme that combines them (`themes/<name>.conf`).
4. For each app you want themed: write `<realfile>.template` next to its
   real config, with `@NAME@` placeholders for whatever module
   variables you used, then add `apps/<app>.conf` pointing `template =`
   and `target =` at the two files, plus a `reload =` command. If that app
   needs values no other app should see, add `modules/<type>/<name>/<app>`
   for the relevant module - optional, per module, per app.
5. Run `loom <name>` to render every configured app's
   template(s) and reload it.

Because module types are independent, most later additions are just a
new preset under an existing type (new colors, same layout) or a whole
new type (a new axis you hadn't split out before) - not a new theme from
scratch. And because each app only sees a module's `common` plus its own
file, adding a module-specific override never risks leaking into another
app's variable set. See `man loom` for the full key reference.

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

Installs the `loom` binary, man page, and shell completions (bash, zsh,
fish) to `$PREFIX` (default `/usr/local`; override `PREFIX`/`DESTDIR` as
usual). It does not create or seed any config - see **Setting up a theme
from scratch** above.

`make uninstall` removes the binary, man page, and completions; your
config under `~/.config/loom` (and any app templates) is untouched.

```sh
make debug   # AddressSanitizer/UBSan build, for development
```

## Keybinding Example (dwm)

```c
static const char *themeselect[]     = { "loom", NULL };
static const char *themewallpaper[]  = { "loom", "wallpaper", "-c", "-l", "10", NULL };

static Key keys[] = {
    /* ... */
    { MODKEY,             XK_t,     spawn, {.v = themeselect} },
    { MODKEY|ShiftMask,   XK_w,     spawn, {.v = themewallpaper} },
};
```

## License

See LICENSE file for license information.
