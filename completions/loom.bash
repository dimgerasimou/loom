# loom(1) completion
# See LICENSE file for copyright and license details.

_loom_list()
{
	loom "${_loom_opts[@]}" list "$@" 2>/dev/null
}

_loom_add()
{
	local w
	while IFS= read -r w; do
		[[ $w == "$cur"* ]] && COMPREPLY+=("$w")
	done
}

_loom()
{
	local cur prev words cword
	_init_completion || return

	local setters="theme variant mode accent"
	local commands="$setters wallpaper apply reset set app get status preview list"
	local -a _loom_opts=()
	local i=1

	while ((i < cword)); do
		case ${words[i]} in
		--config) _loom_opts=(--config "${words[i + 1]}"); ((i += 2)) ;;
		-*) ((i++)) ;;
		*) break ;;
		esac
	done

	if [[ $prev == --config ]]; then
		_filedir -d
		return
	fi

	if ((cword == i)); then
		COMPREPLY=($(compgen -W "$commands -f --force -v --verbose --config -h --help --version" -- "$cur"))
		return
	fi

	local cmd=${words[i]} n=$((cword - i))

	case $cmd in
	theme | variant | mode | accent)
		COMPREPLY=($(compgen -W "$setters" -- "$cur"))
		case $prev in
		theme) _loom_add < <(_loom_list themes) ;;
		variant) _loom_add < <(_loom_list variants) ;;
		mode) COMPREPLY+=($(compgen -W "dark light toggle" -- "$cur")) ;;
		accent) _loom_add < <(_loom_list accents) ;;
		esac
		;;
	wallpaper)
		if ((n == 1)); then
			COMPREPLY=($(compgen -W "--output --current" -- "$cur"))
			_loom_add < <(_loom_list wallpapers)
			compopt -o filenames
			_filedir '@(jpg|jpeg|png|webp|bmp|gif|tif|tiff|JPG|JPEG|PNG)'
		fi
		;;
	set)
		if ((n == 1)); then
			COMPREPLY=($(compgen -W "--all --dark --light" -- "$cur"))
			_loom_add < <(_loom_list vars)
		elif ((n == 2)) && [[ $prev == -* ]]; then
			_loom_add < <(_loom_list vars)
		fi
		;;
	app)
		if ((n == 1)); then
			_loom_add < <(_loom_list apps)
		elif ((n == 2)); then
			COMPREPLY=($(compgen -W "on off" -- "$cur"))
		fi
		;;
	status)
		((n == 1)) && COMPREPLY=($(compgen -W "--json" -- "$cur"))
		;;
	preview)
		if ((n == 1)); then
			_loom_add < <(_loom_list themes)
		elif ((n == 2)); then
			_loom_add < <(_loom_list variants "$prev")
		fi
		;;
	list)
		if ((n == 1)); then
			COMPREPLY=($(compgen -W "themes variants modes accents apps wallpapers vars" -- "$cur"))
		elif ((n == 2)) && [[ $prev == variants ]]; then
			_loom_add < <(_loom_list themes)
		elif ((n == 2)) && [[ $prev == @(themes|accents|apps|wallpapers|vars) ]]; then
			COMPREPLY=($(compgen -W "--json" -- "$cur"))
		fi
		;;
	esac
} &&
	complete -F _loom loom
