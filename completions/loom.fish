# loom(1) completion
# See LICENSE file for copyright and license details.

function __loom_config_root
    if set -q XDG_CONFIG_HOME
        echo "$XDG_CONFIG_HOME/loom"
    else
        echo "$HOME/.config/loom"
    end
end

function __loom_config_root_arg
    set -l cmd (commandline -opc)
    if test (count $cmd) -ge 2; and test "$cmd[2]" = --config; and test (count $cmd) -ge 3
        echo $cmd[3]
        return
    end
    __loom_config_root
end

# Tokens after "loom" (and after "--config <dir>", if present).
function __loom_args
    set -l cmd (commandline -opc)
    set -e cmd[1]
    if test (count $cmd) -ge 2; and test "$cmd[1]" = --config
        set -e cmd[2]
        set -e cmd[1]
    end
    printf '%s\n' $cmd
end

function __loom_is_first_arg
    test (count (__loom_args)) -eq 0
end

function __loom_subcmd_is
    set -l tokens (__loom_args)
    test (count $tokens) -ge 1; and test "$tokens[1]" = "$argv[1]"
end

# Tokens after "module".
function __loom_module_args
    set -l tokens (__loom_args)
    set -e tokens[1]
    printf '%s\n' $tokens
end

function __loom_themes
    set -l dir (__loom_config_root_arg)/themes
    for f in $dir/*.conf
        test -e $f; or continue
        basename $f .conf
    end
end

function __loom_wallpapers
	set -l root (__loom_config_root)
	set -l dir
	test -f $root/wallpaper.conf
	and set dir (string replace -r '^\s*dir\s*=\s*' '' -- (string match -r '^\s*dir\s*=.*' < $root/wallpaper.conf) | string trim)[-1]
	test -n "$dir"; or set dir $root/wallpapers
	set dir (string replace -r '^~' $HOME -- $dir)
	for f in $dir/*.{jpg,jpeg,png,webp,bmp,gif,tif,tiff} $dir/*/*.{jpg,jpeg,png,webp,bmp,gif,tif,tiff}
		test -e $f; and echo $f
	end
end

function __loom_module_types
    set -l dir (__loom_config_root_arg)/modules
    for d in $dir/*/
        basename $d
    end
end

function __loom_module_presets
    set -l tokens (__loom_module_args)
    set -l type $tokens[2]
    set -l dir (__loom_config_root_arg)/modules/$type
    for d in $dir/*/
        basename $d
    end
end

# --config <dir> (leave default path completion in place for its value)
complete -c loom -n __loom_is_first_arg -l config -d option -r

# top-level flags and subcommands / theme names
# (fish's pager groups candidates that share a description, so options,
# commands, and themes each use one label to stay visually separated
# instead of a per-flag description.)
complete -c loom -f -n __loom_is_first_arg -s h -l help -d option
complete -c loom -f -n __loom_is_first_arg -s f -l force -d 'rewrite and reload every app'
complete -c loom -f -n __loom_is_first_arg -s v -l verbose -d 'print what is written or skipped'
complete -c loom -f -n __loom_is_first_arg -l list -d option
complete -c loom -f -n __loom_is_first_arg -l current -d option
complete -c loom -f -n __loom_is_first_arg -a wallpaper -d command
complete -c loom -f -n __loom_is_first_arg -a module -d command
complete -c loom -f -n __loom_is_first_arg -a '(__loom_themes)' -d theme

# wallpaper [image | --output name | --current]
complete -c loom -f -n '__loom_subcmd_is wallpaper' -l output -d 'set the wallpaper on one output' -r
complete -c loom -f -n '__loom_subcmd_is wallpaper' -l current -d 'print the current wallpaper'
complete -c loom -f -n '__loom_subcmd_is wallpaper' -a '(__loom_wallpapers)' -d wallpaper
complete -c loom -r -n '__loom_subcmd_is wallpaper' -k -a '(__fish_complete_suffix .jpg .jpeg .png .webp .bmp .gif .tif .tiff)' -d image

# module list|current|set
complete -c loom -f -n '__loom_subcmd_is module; and test (count (__loom_module_args)) -eq 0' -a 'list current set' -d command
complete -c loom -f -n '__loom_subcmd_is module; and contains -- (__loom_module_args)[1] list current; and test (count (__loom_module_args)) -eq 1' -a '(__loom_module_types)' -d type
complete -c loom -f -n '__loom_subcmd_is module; and test (__loom_module_args)[1] = set; and test (count (__loom_module_args)) -eq 1' -a '(__loom_module_types)' -d type
complete -c loom -f -n '__loom_subcmd_is module; and test (__loom_module_args)[1] = set; and test (count (__loom_module_args)) -eq 2' -a '(__loom_module_presets)' -d preset
