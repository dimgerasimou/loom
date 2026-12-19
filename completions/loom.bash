# loom(1) completion
# See LICENSE file for copyright and license details.

_loom_config_root()
{
	if [[ -n $XDG_CONFIG_HOME ]]; then
		printf '%s/loom' "$XDG_CONFIG_HOME"
	else
		printf '%s/.config/loom' "$HOME"
	fi
}

_loom_themes()
{
	local dir=$1 f
	for f in "$dir"/themes/*.conf; do
		[[ -e $f ]] || continue
		f=${f##*/}
		printf '%s\n' "${f%.conf}"
	done
}

_loom_wallpaper_dir()
{
	local dir
	dir=$(sed -n 's/^[[:space:]]*dir[[:space:]]*=[[:space:]]*//p' "$1/wallpaper.conf" 2>/dev/null | tail -n1)
	dir=${dir%"${dir##*[![:space:]]}"}
	[[ -n $dir ]] || dir=$1/wallpapers
	printf '%s' "${dir/#\~/$HOME}"
}

_loom_wallpapers()
{
	local dir f ext
	dir=$(_loom_wallpaper_dir "$1")
	for ext in jpg jpeg png webp bmp gif tif tiff; do
		for f in "$dir"/*."$ext" "$dir"/*/*."$ext"; do
			[[ -e $f ]] || continue
			printf '%s\n' "$f"
		done
	done
}

_loom_module_types()
{
	local dir=$1 d
	for d in "$dir"/modules/*/; do
		[[ -d $d ]] || continue
		d=${d%/}
		printf '%s\n' "${d##*/}"
	done
}

_loom_module_presets()
{
	local dir=$1 type=$2 d
	for d in "$dir"/modules/"$type"/*/; do
		[[ -d $d ]] || continue
		d=${d%/}
		printf '%s\n' "${d##*/}"
	done
}

_loom()
{
	local cur prev words cword
	_init_completion || return

	local config_root
	config_root=$(_loom_config_root)

	# --config must come first, right after the binary name
	local start=1
	if [[ ${words[1]} == --config ]]; then
		if [[ -n ${words[2]} ]]; then
			config_root=${words[2]}
		fi
		start=3
	fi

	if [[ $prev == --config ]]; then
		_filedir -d
		return
	fi

	if ((cword == start)); then
		COMPREPLY=($(compgen -W "-h --help -f --force -v --verbose --list --current --config wallpaper module $(_loom_themes "$config_root")" -- "$cur"))
		return
	fi

	case ${words[start]} in
	wallpaper)
		if ((cword == start + 1)); then
			local w
			COMPREPLY=($(compgen -W "--output --current" -- "$cur"))
			while IFS= read -r w; do
				[[ $w == "$cur"* ]] && COMPREPLY+=("$w")
			done < <(_loom_wallpapers "$config_root")
			compopt -o filenames
			_filedir '@(jpg|jpeg|png|webp|bmp|gif|tif|tiff|JPG|JPEG|PNG)'
		fi
		;;
	module)
		if ((cword == start + 1)); then
			COMPREPLY=($(compgen -W "list current set" -- "$cur"))
			return
		fi
		case ${words[start + 1]} in
		list | current)
			if ((cword == start + 2)); then
				COMPREPLY=($(compgen -W "$(_loom_module_types "$config_root")" -- "$cur"))
			fi
			;;
		set)
			if ((cword == start + 2)); then
				COMPREPLY=($(compgen -W "$(_loom_module_types "$config_root")" -- "$cur"))
			elif ((cword == start + 3)); then
				COMPREPLY=($(compgen -W "$(_loom_module_presets "$config_root" "${words[start + 2]}")" -- "$cur"))
			fi
			;;
		esac
		;;
	esac
} &&
	complete -F _loom loom
