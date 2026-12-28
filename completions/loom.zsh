#compdef loom
# See LICENSE file for copyright and license details.

_loom_list() {
	local -a lines
	lines=("${(@f)$(loom $_loom_opts list "$@" 2>/dev/null)}")
	reply=(${lines:#})
}

_loom() {
	local -a _loom_opts reply
	local setters=(theme variant mode accent)
	local commands=(
		'theme:pick a theme'
		'variant:pick a variant'
		'mode:switch between dark and light'
		'accent:pick the accent'
		'wallpaper:pick or set a wallpaper'
		'apply:render everything again'
		'reset:go back to config.ini'
		'set:set a variable'
		'app:theme an app or leave it as it is'
		'get:print one variable'
		'status:print the current choices'
		'preview:show a palette'
		'list:print themes, variants, accents...'
	)
	local i=2

	while (( i < CURRENT )); do
		case $words[i] in
		--config) _loom_opts=(--config $words[i+1]); (( i += 2 )) ;;
		-*) (( i++ )) ;;
		*) break ;;
		esac
	done

	if [[ $words[CURRENT-1] == --config ]]; then
		_files -/
		return
	fi

	if (( CURRENT == i )); then
		_describe 'command' commands
		compadd -- -f --force -v --verbose --config -h --help --version
		return
	fi

	local cmd=$words[i] n=$(( CURRENT - i )) prev=$words[CURRENT-1]

	case $cmd in
	theme|variant|mode|accent)
		compadd -a setters
		case $prev in
		theme) _loom_list themes; compadd -a reply ;;
		variant) _loom_list variants; compadd -a reply ;;
		mode) compadd dark light toggle ;;
		accent) _loom_list accents; compadd -a reply ;;
		esac
		;;
	wallpaper)
		if (( n == 1 )); then
			compadd -- --output --current
			_loom_list wallpapers
			compadd -f -a reply
			_files -g '*.(jpg|jpeg|png|webp|bmp|gif|tif|tiff)(-.)'
		fi
		;;
	set)
		if (( n == 1 )); then
			compadd -- --all --dark --light
			_loom_list vars; compadd -a reply
		elif (( n == 2 )) && [[ $prev == -* ]]; then
			_loom_list vars; compadd -a reply
		fi
		;;
	app)
		if (( n == 1 )); then
			_loom_list apps; compadd -a reply
		elif (( n == 2 )); then
			compadd on off
		fi
		;;
	status)
		(( n == 1 )) && compadd -- --json
		;;
	preview)
		if (( n == 1 )); then
			_loom_list themes; compadd -a reply
		elif (( n == 2 )); then
			_loom_list variants $prev; compadd -a reply
		fi
		;;
	list)
		if (( n == 1 )); then
			compadd themes variants modes accents apps wallpapers vars
		elif (( n == 2 )) && [[ $prev == variants ]]; then
			_loom_list themes; compadd -a reply
		elif (( n == 2 )) && [[ $prev == (themes|accents|apps|wallpapers|vars) ]]; then
			compadd -- --json
		fi
		;;
	esac
}

_loom "$@"
