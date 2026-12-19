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
~/.config/loom/
├── modules/<type>/<name>/       one variable-set source per app, plus an optional shared one
│   ├── common                   KEY = value lines, or an executable that prints them - seen by every app
│   └── <app>                    same mechanism, only merged in when rendering that one app
├── themes/<name>.conf           module selections (any key matching a modules/<type> dir), apps=, then literal overrides
├── apps/<name>.conf             enabled=, requires=, reload=, one or more [file] blocks
├── templates/<app>/...          the templates, with @NAME@ macros
└── scripts/...                  helper scripts a reload= line can call

~/.config/waybar/                an actually-themed app's own directory
├── style.css                    hand-written, starts with @import url("colors.css");
└── colors.css                   written by loom, never edited by hand
```

**loom only writes small colours files.** Each themed app's real config
stays hand-written and pulls the generated file in with its own include
mechanism (`@import`, `include`, `source`, `require`...). The whole theme
lives in `~/.config/loom`, and the generated files are plain output that
version control can ignore - see **Where templates live** below.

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
templates use (see **Where templates live** below). So a palette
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
wal -i "$LOOM_WALLPAPER" -n -q -o /dev/null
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
`~/.config/loom/apps/waybar.conf`:

```
enabled  = yes
requires = waybar
reload   = pkill -USR2 waybar

[file]
template = templates/waybar/colors.css
target   = ~/.config/waybar/colors.css
```

`requires` lists commands (looked up in `$PATH`) or paths (anything with
a `/`) the app needs; if one is missing the app is skipped, so the same
config directory works on a machine without waybar. A file whose content
hasn't changed is not rewritten, and `reload` only runs when at least one
of the app's files changed, so re-applying the current theme leaves
running apps alone (`loom -f` forces both).

`template`, `target`, and `reload` are all macro-substituted before use -
that's what lets a template *path* depend on a theme variable (see
**Where templates live**), and `reload` is handed to `sh -c` verbatim, so
anything more involved than a one-liner (e.g. "only restart if running,
wait for the old process to actually die") is just a plain script
referenced from there - never logic in the binary.

Full file-format reference: `man loom` (or `docs/loom.1`).

## Where templates live

A relative `template =` path is resolved against `~/.config/loom`, so the
recommended layout keeps every template there and has loom write one
small colours file per app:

```
~/.config/loom/templates/waybar/colors.css  ->  ~/.config/waybar/colors.css
~/.config/loom/templates/kitty/theme.conf   ->  ~/.config/kitty/theme.conf
~/.config/loom/templates/hypr/colors.lua    ->  ~/.config/hypr/lua/colors.lua
```

with `~/.config/loom/templates/waybar/colors.css` reading:

```
@define-color base   @BG@;
@define-color accent @ACCENT@;
```

The app's own config only gains its include line and never contains a
macro. An app with no include mechanism can still have a template next to
its real file (`template = ~/.config/dunst/dunstrc.template`).

When one target needs a different template per style or palette, embed
the macro in the template's *file name*:

```
templates/picom/corners.@STYLE@.conf  ->  ~/.config/picom/corners.conf
```

resolves to `corners.rounded.conf` or `corners.square.conf` depending on
the active theme's `STYLE` variable (set that in every style's `common`
file for this to work - see the `rounded` example above).

## Colour filters

Apps disagree on how to write a colour, so a macro can pass its value
through filters: `@NAME|filter|filter...@`. The value must be a colour
written as `#rrggbb`, `#rrggbbaa`, `rrggbb` or `rrggbbaa`.

Adjustments, applied in order:

| filter         | does                                          |
|----------------|-----------------------------------------------|
| `alpha:A`      | sets the opacity to A (0 to 1)                |
| `darken:F`     | mixes F (0 to 1) of black in                  |
| `lighten:F`    | mixes F of white in                           |
| `mix:NAME:F`   | mixes F of the colour in variable NAME in     |

Formats, which must come last (`#1e1e2e` shown):

| filter | gives                   | used by               |
|--------|-------------------------|-----------------------|
| `hex`  | `#1e1e2e`               | CSS, kitty, zathura   |
| `hexa` | `#1e1e2eff`             |                       |
| `raw`  | `1e1e2e`                | Hyprland `rgb(...)`   |
| `rawa` | `1e1e2eff`              | fuzzel, `rgba(...)`   |
| `argb` | `0xFF1E1E2E`            | hyprtoolkit           |
| `rgb`  | `30,30,46`              | Qt colour schemes     |
| `rgba` | `rgba(30, 30, 46, 1)`   | CSS                   |

A format takes an optional opacity, so `@BG|rgba:0.85@` and
`@BG|alpha:0.85|rgba@` are the same. Without a format the result is `hex`,
or `hexa` when the colour isn't fully opaque. Filters work in module
values too:

```
# modules/palette/mocha/common
BG      = #1e1e2e
ACCENT  = #89b4fa
SURFACE = @BG|mix:ACCENT:0.1@
```

A value that isn't a colour, or an unknown filter, stops the apply before
anything is written.

## Usage

```
loom                            # pick a theme from a menu and apply it
loom <name>                     # apply a theme directly, no prompt
loom -f <name>                  # same, rewriting and reloading every app
loom -v <name>                  # same, printing what was written or skipped
loom --list                     # list configured theme names
loom --current                  # print the currently active theme
loom --config <dir>             # use a different config directory
loom wallpaper                  # pick a wallpaper, set it, re-apply the theme
loom wallpaper <image>          # same, with that image
loom wallpaper --output <name>  # set the current wallpaper on one output
loom wallpaper --current        # print the current wallpaper
loom module list [type]         # list module types, or presets under one
loom module current [type]      # print the current theme's active preset(s)
loom module set <type> <name>   # one-shot: re-apply the current theme
                                   # with <type> swapped to <name>; not
                                   # persisted, next apply reverts
```

The menu is `fuzzel --dmenu` by default, called with `-p PROMPT` added;
set `MENUCMD` to use another (e.g. `MENUCMD="rofi -dmenu" loom`).

## Wallpapers

`~/.config/loom/wallpaper.conf` says where images are picked from and how
they are set. loom runs the commands with `sh -c`, with the image's path
in `$LOOM_WALLPAPER` (and the output's name in `$LOOM_OUTPUT`):

```
dir    = ~/Pictures/Wallpapers
set    = awww img "$LOOM_WALLPAPER" --transition-type grow --transition-duration 1.2
output = ~/.config/loom/scripts/awww-output
```

`loom wallpaper` lists the images in `dir/<current theme>/`, or every
image in `dir` and its subdirectories if the theme has none of its own.
The chosen image is linked from `~/.local/state/loom/wallpaper`, `set` is
run, and the current theme is re-applied, so a palette generated from the
wallpaper follows it. Every app's variables include `WALLPAPER`, and
`$LOOM_WALLPAPER` is set for palette generators and reload commands.

`output` is for an output that appears later, such as a monitor plugged
in: have the compositor run `loom wallpaper --output NAME` when it does.
With Hyprland and awww, the daemon learns about a new output a moment
after the hook runs, so `scripts/awww-output` waits for it:

```sh
#!/bin/sh
i=0
until awww query 2>/dev/null | grep -qF ": $LOOM_OUTPUT: "; do
	i=$((i + 1))
	[ "$i" -le 40 ] || exit 1
	sleep 0.05
done
awww query | grep -F ": $LOOM_OUTPUT: " | grep -qF "image: $LOOM_WALLPAPER" && exit 0
exec awww img --outputs "$LOOM_OUTPUT" --transition-type none "$LOOM_WALLPAPER"
```

Without `wallpaper.conf`, images come from `~/.config/loom/wallpapers`
and nothing is run.

## Setting up a theme from scratch

Nothing ships pre-configured, so a first setup looks like:

1. Create the config directory: `mkdir -p ~/.config/loom/{modules/palette/<name>,modules/style/<name>,themes,apps}`
   (or whatever module types you want - each is just `modules/<type>/<name>`).
2. Add a `common` file under each (`modules/palette/<name>/common`,
   `modules/style/<name>/common`) - see the `nord` and `rounded` examples above.
3. Add a theme that combines them (`themes/<name>.conf`).
4. For each app you want themed: write `templates/<app>/<file>` with
   `@NAME@` placeholders for whatever module variables you used, add the
   include line to the app's own config, then add `apps/<app>.conf`
   pointing `template =` and `target =` at the two files, plus a
   `reload =` command. If that app needs values no other app should see,
   add `modules/<type>/<name>/<app>` for the relevant module - optional,
   per module, per app.
5. Run `loom <name>` to render every configured app's
   template(s) and reload it.

Because module types are independent, most later additions are just a
new preset under an existing type (new colors, same layout) or a whole
new type (a new axis you hadn't split out before) - not a new theme from
scratch. And because each app only sees a module's `common` plus its own
file, adding a module-specific override never risks leaking into another
app's variable set. See `man loom` for the full key reference.

## Dependencies

- a menu taking `-p PROMPT` and a list on stdin (`fuzzel` by default, or
  anything via `MENUCMD`)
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

## Keybinding

Bind `loom` (theme picker) and `loom wallpaper` (wallpaper picker) to keys
in your compositor, e.g. with Hyprland's Lua config, a bind whose
dispatcher is `hl.dsp.exec_cmd("loom wallpaper")`.

## License

See LICENSE file for license information.
