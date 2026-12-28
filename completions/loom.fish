# loom(1) completion
# See LICENSE file for copyright and license details.

# Tokens after "loom", without the options.
function __loom_args
    set -l cmd (commandline -opc)
    set -e cmd[1]
    while test (count $cmd) -gt 0; and string match -q -- '-*' $cmd[1]
        if test "$cmd[1]" = --config
            set -e cmd[1]
        end
        set -e cmd[1]
    end
    printf '%s\n' $cmd
end

function __loom_list
    set -l cmd (commandline -opc)
    set -l opts
    if set -l i (contains -i -- --config $cmd); and test (count $cmd) -gt $i
        set opts --config $cmd[(math $i + 1)]
    end
    loom $opts list $argv 2>/dev/null
end

function __loom_none
    test (count (__loom_args)) -eq 0
end

function __loom_cmd
    set -l a (__loom_args)
    test (count $a) -ge 1; and contains -- $a[1] $argv
end

function __loom_last
    set -l a (__loom_args)
    test (count $a) -ge 1; and test "$a[-1]" = $argv[1]
end

function __loom_nth
    set -l a (__loom_args)
    test (count $a) -eq $argv[1]
end

complete -c loom -f
complete -c loom -s f -l force -d 'write every file and run every reload'
complete -c loom -s v -l verbose -d 'print what is written, skipped or unchanged'
complete -c loom -l config -r -a '(__fish_complete_directories)' -d 'use another config directory'
complete -c loom -s h -l help -d 'print help'
complete -c loom -l version -d 'print the version'

complete -c loom -n __loom_none -a theme -d 'pick a theme'
complete -c loom -n __loom_none -a variant -d 'pick a variant'
complete -c loom -n __loom_none -a mode -d 'switch between dark and light'
complete -c loom -n __loom_none -a accent -d 'pick the accent'
complete -c loom -n __loom_none -a wallpaper -d 'pick or set a wallpaper'
complete -c loom -n __loom_none -a apply -d 'render everything again'
complete -c loom -n __loom_none -a reset -d 'go back to config.ini'
complete -c loom -n __loom_none -a set -d 'set a variable'
complete -c loom -n __loom_none -a app -d 'theme an app, or leave it as it is'
complete -c loom -n __loom_none -a get -d 'print one variable'
complete -c loom -n __loom_none -a status -d 'print the current choices'
complete -c loom -n __loom_none -a preview -d 'show a palette'
complete -c loom -n __loom_none -a list -d 'print themes, variants, accents...'

set -l setters theme variant mode accent
complete -c loom -n "__loom_cmd $setters" -a "$setters"
complete -c loom -n "__loom_cmd $setters; and __loom_last theme" -a '(__loom_list themes)'
complete -c loom -n "__loom_cmd $setters; and __loom_last variant" -a '(__loom_list variants)'
complete -c loom -n "__loom_cmd $setters; and __loom_last mode" -a 'dark light toggle'
complete -c loom -n "__loom_cmd $setters; and __loom_last accent" -a '(__loom_list accents)'

complete -c loom -n '__loom_cmd wallpaper; and __loom_nth 1' -a '--output --current'
complete -c loom -n '__loom_cmd wallpaper; and __loom_nth 1' -a '(__loom_list wallpapers)'
complete -c loom -n '__loom_cmd wallpaper; and __loom_nth 1' -F

complete -c loom -n '__loom_cmd set; and __loom_nth 1' -a '--all --dark --light'
complete -c loom -n '__loom_cmd set; and __loom_nth 1' -a '(__loom_list vars)'
complete -c loom -n '__loom_cmd set; and __loom_nth 2; and string match -q -- "-*" (__loom_args)[2]' -a '(__loom_list vars)'
complete -c loom -n '__loom_cmd app; and __loom_nth 1' -a '(__loom_list apps)'
complete -c loom -n '__loom_cmd app; and __loom_nth 2' -a 'on off'
complete -c loom -n '__loom_cmd status; and __loom_nth 1' -a --json
complete -c loom -n '__loom_cmd preview; and __loom_nth 1' -a '(__loom_list themes)'
complete -c loom -n '__loom_cmd preview; and __loom_nth 2' -a '(__loom_list variants (__loom_args)[2])'
complete -c loom -n '__loom_cmd list; and __loom_nth 1' -a 'themes variants modes accents apps wallpapers vars'
complete -c loom -n '__loom_cmd list; and __loom_nth 2; and __loom_last variants' -a '(__loom_list themes)'
complete -c loom -n '__loom_cmd list; and __loom_nth 2; and contains -- (__loom_args)[2] themes accents apps wallpapers vars' -a --json
