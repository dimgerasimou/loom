# loom

Themes the whole desktop from one place, in dark and light.

A theme is a family of colour variants (Catppuccin Mocha, Macchiato,
Frappé, Latte), each dark or light. loom uses the variant for the current
mode, fills in any colour the theme leaves out, and renders every app's
templates with those colours and your own variables. It knows nothing
about any app: everything is plain text in `~/.config/loom`.

- **Dark and light** as one switch: `loom mode toggle` swaps the colours,
  the wallpaper, and anything your `on_change` hook ties to it (GTK,
  libadwaita, browsers).
- **Accents by name**: `loom accent purple` uses the theme's purple. Every
  variant keeps its own accent, so Mocha can be purple and Latte blue.
- **Short themes**: a theme needs a background, a foreground and eight
  hues. loom derives the rest.
- **One folder per app**: drop a template in `apps/waybar/` and it is
  written to `~/.config/waybar/`. Adding an app never needs a new loom.
- **Safe**: everything is rendered in memory first, nothing is written
  unless all of it worked, only changed files are written, and only their
  apps are reloaded.

## Install

On Arch Linux it is in the AUR: `paru -S loom-theme-git`. `cd arch && makepkg -fsi`
packages this folder instead, with your own changes.

Anywhere else:

    make
    sudo make install

Needs a C23 compiler. Installs the binary, the man page and bash, zsh and
fish completions.

## The config folder

```
~/.config/loom/
├── config.ini              starting choices, your variables, wallpapers, hooks
├── themes/
│   ├── catppuccin.ini      one file per theme, one section per variant
│   └── matugen             an executable: a theme generated from the wallpaper
└── apps/
    ├── waybar/
    │   ├── colors.css      -> ~/.config/waybar/colors.css
    │   └── app.ini         optional: reload command and other settings
    └── kitty/
        └── theme.conf      -> ~/.config/kitty/theme.conf

~/.local/state/loom/
├── state.ini               the choices you made with commands (written by loom)
└── wallpaper               link to the current wallpaper
```

loom only writes small colour files. Each app's own config stays
hand-written and pulls the colours in with its include mechanism
(`@import`, `include`, `source`, `require`), so the generated files can be
left out of version control.

## config.ini

Every key is optional.

```ini
[loom]
theme     = catppuccin
mode      = dark
accent    = blue
menu      = fuzzel --dmenu
on_change = sh ~/.config/loom/scripts/system-mode

[vars]
font      = Inter
opacity   = 0.85
gtk_theme = adw-gtk3-dark

[vars.light]
opacity   = 0.92
gtk_theme = adw-gtk3

[wallpaper]
dir    = ~/Pictures/Wallpapers
set    = awww img "$LOOM_WALLPAPER" --transition-type grow
output = awww img --outputs "$LOOM_OUTPUT" "$LOOM_WALLPAPER"
```

| Section | Key | Meaning |
|---|---|---|
| `[loom]` | `theme`, `mode`, `accent`, `variant.dark`, `variant.light` | Starting choices. A choice made with a command wins until `loom reset`. |
| `[loom]` | `accent.<theme>.<variant>` | The accent of one variant, like `accent.catppuccin.latte`. The others use `accent`. |
| `[loom]` | `menu` | Menu command, called with `-p PROMPT`. Default `fuzzel --dmenu`. |
| `[loom]` | `on_change` | Runs after an apply that wrote anything. |
| `[loom]` | `vars` | A command that prints more variables, see [Computed variables](#computed-variables). |
| `[vars]` | any | Your own variables for every template. |
| `[vars.dark]`, `[vars.light]` | any | Override `[vars]` in one mode. |
| `[vars.<theme>]`, `[vars.<theme>.<mode>]` | any | Override them for one theme, like `[vars.rose-pine.light]`. |
| `[wallpaper]` | `dir`, `set`, `output` | Where wallpapers are picked from, the command that sets one everywhere, and the one for a single output. |

## Themes

One INI file per theme. Each section is a variant with `mode = dark` or
`mode = light`. Keys before the first section are shared by every variant,
and a value can refer to any other with `@name@`, before or after it. That
lets a theme keep its own colour names and map them once:

```ini
# themes/catppuccin.ini
name   = Catppuccin
bg     = @base@
fg     = @text@
orange = @peach@
purple = @mauve@
cyan   = @teal@

[mocha]
mode  = dark
base  = #1e1e2e
text  = #cdd6f4
peach = #fab387
...

[latte]
mode  = light
base  = #eff1f5
...
```

### Colour names

Every theme provides the same names, so every template works with every
theme.

| Names | If the theme leaves them out |
|---|---|
| `bg`, `fg`, `red`, `orange`, `yellow`, `green`, `cyan`, `blue`, `purple`, `pink` | Required |
| `bg_dim`, `bg_dim2` | `bg`, darker |
| `surface0`, `surface1`, `surface2` | `bg` moving toward `fg` |
| `overlay0`, `overlay1`, `overlay2` | further toward `fg` |
| `fg_dim2`, `fg_dim` | almost `fg` |
| `error`, `warning`, `success`, `info` | `red`, `yellow`, `green`, `blue` |
| `accent` | the colour named by your accent choice |
| `accent2` | `accent` |
| `border` | `accent` |
| `cursor`, `cursor_text` | `fg`, and `bg_dim2` (dark) or `bg` (light) |
| `mark1`, `mark2`, `mark3` | `accent2`, `purple`, `cyan` |
| `black`, `black_bright`, `white`, `white_bright` | terminal black and white: `surface1`, `surface2`, `fg_dim2`, `fg_dim` in dark mode; `fg_dim`, `fg_dim2`, `surface2`, `surface1` in light mode |
| `red_bright`, `green_bright`, `yellow_bright`, `blue_bright`, `pink_bright`, `cyan_bright` | the same colour without `_bright` |

A theme may add any other colour (Catppuccin's `lavender`, `sapphire`...).
Templates can use them, and they can be picked as the accent.

### Mode and variant

`loom mode light` uses the variant you last picked for light mode, or the
theme's first light variant. `loom variant macchiato` makes Macchiato the
dark variant from then on. A theme with one variant per mode needs no
variant choice at all.

### Generated themes

An executable in `themes/` (with no extension) is run with `LOOM_MODE` and
`LOOM_WALLPAPER` set and must print a theme in the same format. Picking a
wallpaper applies again, so its colours follow the wallpaper. If it fails,
nothing is written.

## Apps

Every file in `apps/<app>/` is a template, written to the same path under
`~/.config/<app>/`. An app is skipped when `~/.config/<app>` doesn't exist.
`apps/<app>/app.ini` is optional:

```ini
reload   = pkill -USR2 waybar
# skip unless these commands or paths exist, instead of checking dir
requires = waybar
# write somewhere other than ~/.config/<app>
dir      = ~/.local/share/color-schemes
enabled  = yes

[files]
# one file somewhere else entirely
theme.json = /var/lib/qsgreet/theme/theme.json

[vars]
# this app's own value, whatever the config or `loom set` says
border_width = 2
```

A `*` in the folders of `dir` or of a target writes to every folder that
matches, for apps that keep several profiles:

```ini
# apps/zen/app.ini: every Zen profile
dir = ~/.config/zen/*.*
```

## Templates

A template is the file as it should look, with `@name@` where a value
goes:

```css
/* apps/waybar/colors.css */
@define-color bg      @bg@;
@define-color surface @surface1|rgba:opacity@;
@define-color accent  @accent@;
```

`@name|filters@` runs a colour through `|`-separated filters:

| Filter | Does |
|---|---|
| `alpha:A` | set the opacity, 0 to 1 |
| `darken:A`, `lighten:A` | move toward black or white |
| `mix:NAME:A` | move toward the colour in variable NAME |
| `hex`, `hexa` | `#rrggbb`, `#rrggbbaa` |
| `raw`, `rawa` | `rrggbb`, `rrggbbaa` |
| `argb` | `0xAARRGGBB` |
| `rgb` | `r,g,b` |
| `rgba[:A]` | `rgba(r, g, b, a)` |

A format must come last. Without one a colour is `#rrggbb`, or `#rrggbbaa`
when it isn't opaque. An amount that isn't a number is the name of a
variable holding one, so `rgba:opacity` follows `[vars.light]`.

Templates also see `mode`, `theme`, `theme_name`, `variant`, `accent_name`,
`wallpaper` and `wallpaper_ext` (its extension, like `jpg`). Later
sources win: these, the theme, `[vars]`, `[vars.<mode>]`,
`[vars.<theme>]`, `[vars.<theme>.<mode>]`. A variable that isn't set stops
the apply before anything is written.

### Computed variables

`[loom] vars` is a command that runs before every apply and prints
`name = value` lines, for values that have to be worked out, like a text
colour that suits the wallpaper:

```ini
[loom]
vars = sh ~/.config/loom/scripts/lock-text @mode@ @fg|raw@ @bg|raw@
```

It can use the other variables, and sees the same `LOOM_` environment as
the hooks (see [Desktop integration](#desktop-integration)). A variable
you set yourself wins over a printed one. If the command fails, nothing
is written.

## Commands

Every choice is a command. Without an argument it opens the menu, so each
one can go straight onto a key.

| Command | Does |
|---|---|
| `loom`, `loom theme [name]` | Pick a theme |
| `loom variant [name]` | Pick a variant; it becomes the default for its mode |
| `loom mode [dark\|light\|toggle]` | Switch mode |
| `loom accent [name]` | Pick the accent of the current variant from the theme's colours |
| `loom wallpaper [image]` | Pick or set a wallpaper, then apply again |
| `loom wallpaper --output NAME` | Put the current wallpaper on one output |
| `loom wallpaper --current` | Print the current wallpaper |
| `loom apply` | Render everything again |
| `loom reset` | Forget the choices made with commands |
| `loom set [--all\|--dark\|--light] [NAME [VALUE]]` | Set a variable for the current mode, both modes or one; without VALUE unset it, without NAME list them |
| `loom app NAME on\|off` | Theme an app, or leave its files as they are; wins over `enabled` in its `app.ini` |
| `loom get NAME[\|filters]` | Print one variable, for scripts |
| `loom status [--json]` | Print the choices; `--json` is a Waybar module |
| `loom preview [theme [variant]]` | Show a palette in the terminal |
| `loom list themes\|variants\|modes\|accents\|apps\|wallpapers\|vars` | Plain lists |
| `loom list themes\|accents\|apps\|wallpapers\|vars --json` | The same with their colours, files or values, for a program that shows them |

Choices combine and apply once: `loom mode light accent purple`.

`-v` prints what was written, skipped or unchanged, `-f` writes and
reloads everything, `--config DIR` reads another folder.

## Wallpapers

The menu lists the first of `dir/<theme>/<mode>/`, `dir/<theme>/`,
`dir/<mode>/` that has images, or else every image in `dir` and its
subfolders. loom remembers the last wallpaper of each mode and brings it
back on a mode switch.

The `set` and `output` commands see `$LOOM_WALLPAPER`, and `output` also
`$LOOM_OUTPUT`. Call `loom wallpaper --output NAME` from your compositor
when a monitor appears.

## Desktop integration

`on_change`, reload commands and the wallpaper commands see `LOOM_THEME`,
`LOOM_VARIANT`, `LOOM_MODE`, `LOOM_ACCENT` and `LOOM_WALLPAPER`. An
`on_change` script keeps the rest of the desktop in step:

```sh
#!/bin/sh
gsettings set org.gnome.desktop.interface color-scheme "prefer-$LOOM_MODE"
gsettings set org.gnome.desktop.interface gtk-theme "$(loom get gtk_theme)"
pkill -RTMIN+10 waybar
```

`color-scheme` is what libadwaita apps, and through the portal browsers
and Electron apps, follow live.

A Waybar module showing the mode:

```jsonc
"custom/loom": {
    "exec": "loom status --json",
    "return-type": "json",
    "signal": 10,
    "format": "{icon}",
    "format-icons": { "dark": "󰖔", "light": "󰖨" },
    "on-click": "loom mode toggle",
    "on-click-right": "loom theme"
}
```

## License

GPL-3.0. See [LICENSE](LICENSE).
