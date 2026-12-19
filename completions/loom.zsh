#compdef loom
# loom(1) completion
# See LICENSE file for copyright and license details.

_loom_config_root() {
	if [[ -n $XDG_CONFIG_HOME ]]; then
		print -r -- "$XDG_CONFIG_HOME/loom"
	else
		print -r -- "$HOME/.config/loom"
	fi
}

_loom_themes() {
	local dir=$1
	print -rl -- "$dir"/themes/*.conf(N:t:r)
}

_loom_module_types() {
	local dir=$1
	print -rl -- "$dir"/modules/*(N/:t)
}

_loom_module_presets() {
	local dir=$1 type=$2
	print -rl -- "$dir"/modules/$type/*(N/:t)
}

_loom_complete_options() {
	local -a opts
	opts=(
		'-h:show help'
		'--help:show help'
		'--list:list configured themes'
		'--current:print current theme'
		'--config:use a different config directory'
		'-f:rewrite and reload every app'
		'--force:rewrite and reload every app'
		'-v:print what is written or skipped'
		'--verbose:print what is written or skipped'
	)
	# note: tag deliberately isn't "options" - zsh's _describe special-cases
	# that name and hides matches until the current word starts with "-"
	_describe -t flags 'option' opts
}

_loom_complete_commands() {
	local -a cmds
	cmds=(
		'wallpaper:install a wallpaper and re-apply the current theme'
		'module:inspect or override a module'
	)
	_describe -t commands 'command' cmds
}

_loom_complete_themes() {
	local -a themes
	themes=(${(f)"$(_loom_themes "$config_root")"})
	_describe -t themes 'theme' themes
}

_loom_complete_wallpapers() {
	local dir
	local -a walls
	dir=$(sed -n 's/^[[:space:]]*dir[[:space:]]*=[[:space:]]*//p' "$config_root/wallpaper.conf" 2>/dev/null | tail -n1)
	dir=${dir%%[[:space:]]#}
	[[ -n $dir ]] || dir=$config_root/wallpapers
	dir=${dir/#\~/$HOME}
	walls=(
		"$dir"/*.(jpg|jpeg|png|webp|bmp|gif|tif|tiff)(N)
		"$dir"/*/*.(jpg|jpeg|png|webp|bmp|gif|tif|tiff)(N)
	)
	_alternative \
		'flags:option:((--output\:"set the wallpaper on one output" --current\:"print the current wallpaper"))' \
		'wallpapers:wallpaper:{compadd "$expl[@]" -f -a walls}' \
		'files:image:_files -g "*.(jpg|jpeg|png|webp|bmp|gif|tif|tiff)"'
}

_loom_complete_module_commands() {
	local -a subs
	subs=(
		'list:list module types, or presets under one'
		'current:print the active preset(s)'
		'set:one-shot override of a module type'
	)
	_describe -t commands 'module command' subs
}

_loom() {
	local config_root
	config_root=$(_loom_config_root)

	# --config must come first, right after the binary name
	local start=2
	if [[ $words[2] == --config ]]; then
		[[ -n $words[3] ]] && config_root=$words[3]
		start=4
	fi

	if [[ $words[CURRENT-1] == --config ]]; then
		_files -/
		return
	fi

	if ((CURRENT == start)); then
		_alternative \
			'flags:option:_loom_complete_options' \
			'commands:command:_loom_complete_commands' \
			'themes:theme:_loom_complete_themes'
		return
	fi

	case $words[start] in
	wallpaper)
		((CURRENT == start + 1)) && _loom_complete_wallpapers
		return
		;;
	module)
		if ((CURRENT == start+1)); then
			_loom_complete_module_commands
			return
		fi
		local -a types
		types=(${(f)"$(_loom_module_types "$config_root")"})
		case $words[start+1] in
		list | current)
			if ((CURRENT == start+2)); then
				_describe -t types 'module type' types
			fi
			;;
		set)
			if ((CURRENT == start+2)); then
				_describe -t types 'module type' types
			elif ((CURRENT == start+3)); then
				local -a presets
				presets=(${(f)"$(_loom_module_presets "$config_root" "$words[start+2]")"})
				_describe -t presets 'preset' presets
			fi
			;;
		esac
		;;
	esac
}

_loom "$@"
