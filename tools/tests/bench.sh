#!/usr/bin/env bash
# Times the game's own work in golden-master sessions, for comparing builds'
# runtime speed.
# Each session plays headless and deterministic, as the golden master plays
# it, one at a time and RUNS times (5 by default), so that the runs don't
# share the CPUs. It prints each session's median wall and user CPU seconds,
# and its hashes, which must be the same for every build that plays the same
# game: a build whose hashes differ plays another game, whatever its speed.
#   tools/tests/bench.sh <build> [session ...]   (default: benchmark doomstacked hugeworld)
#   tools/tests/bench.sh --turns <build> [session ...]   (one turn, animations off)
#   tools/tests/bench.sh --turns <build> critical-mass   (Rome on Sid, Most Aggressive)
#
# The build is the game's executable, a directory that holds it, or a cargo
# target directory, whose release build it plays.
# The virtual clock of deterministic mode stands in for presentation waits,
# so the wall time measures the game's work.
# CIV3_DIR points to the game install. BENCH_KEEP=1 keeps the
# sessions' overlays and logs, in the folder it names.
{
set -euo pipefail

: "${1:?usage: $0 [--turns] <build> [session ...]}"
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if [[ $1 == --slots-held ]]; then
	shift
else
	source "$repo/tools/tests/heavy.sh"
	# Acquire before timing starts and keep the same reservation between runs.
	exec "$repo/tools/tests/tool.sh" golden slot --slots=all -- "$BASH" "$0" --slots-held "$@"
fi
turns=false
if [[ $1 == --turns ]]; then
	turns=true
	shift
	# The normal player build trusts the path search's memos.
	export CIV3R_SCAN_MEMO=${CIV3R_SCAN_MEMO:-on}
fi
build=${1:?expected a build}
shift
sessions=("$@")
if ((${#sessions[@]} == 0)); then
	if $turns; then
		sessions=(benchmark doomstacked idleworkers unvote table stealthattack growthlimit)
	else
		sessions=(benchmark doomstacked hugeworld)
	fi
fi
runs=${RUNS:-5}
if [[ -f $build ]]; then
	exe=$(cd "$(dirname "$build")" && pwd)/$(basename "$build")
elif [[ -f $build/EightyShields ]]; then
	exe=$(cd "$build" && pwd)/EightyShields
else
	exe=$(cd "$build" && pwd)/release/EightyShields
fi
work=$(mktemp -d)
[[ -n ${BENCH_KEEP:-} ]] && echo "bench.sh: keeping $work" >&2
trap '[[ -n ${BENCH_KEEP:-} ]] || rm -rf "$work"' EXIT
tool=$("$repo/tools/tests/tool.sh" --path)
list=$("$tool" golden list)
"$tool" golden install "$work/game"

# Saves replace the ini's preferences, so switch off their nine movement
# and animation settings in the game. A new scenario takes them from the
# ini. The map can report idle during a notice as well as a prompt.
# Advance through both until the first idle map after autosave.
turn_script() {
	local advances i xy
	turn_key=shift+RETURN
	case $1 in
		critical-mass)
			advances=22
			scenario='Critical Mass.biq'
			ini='Prefs Format=2;Latest Scenario=Scenarios\Critical Mass.biq;Faction0=1;Preferences=00000000000110001010000000001110'
			;;
		benchmark) advances=10 ;;
		doomstacked) advances=0 ;;
		idleworkers) advances=2; turn_key=RETURN ;;
		unvote) advances=4 ;;
		table) advances=15 ;;
		stealthattack) advances=5 ;;
		growthlimit) advances=20 ;;
		*) echo "bench.sh: no turn script for $1" >&2; exit 2 ;;
	esac
	if [[ -n $scenario ]]; then
		# Civ-Content, Rome, Sid, Most Aggressive, and the opening notice.
		script='wait idle;click 281 510;wait idle;click 281 510;wait idle;key RETURN;wait idle;click 887 731;wait idle;click 799 611;wait idle;key RETURN;wait idle;key RETURN;wait idle'
	else
		script='wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle;click 726 232;wait idle;key ctrl+p;wait idle'
		for xy in '110 353' '110 375' '110 397' '110 419' '406 353' '406 375' '406 397' '406 419' '406 441'; do
			script+=";click $xy;wait idle"
		done
		script+=";click 968 740;wait idle"
	fi
	script+=";key $turn_key;wait idle"
	for ((i = 0; i < advances; i++)); do script+=';key RETURN;wait idle'; done
	script+=';hash;quit'
}

turn_ms() {
	local prefs autosaves settings expected=1
	prefs=$(sed -n 's/^Preferences=\([01]*\).*/\1/p' "$1/Conquests/conquests.ini")
	autosaves=("$1"/Conquests/Saves/Auto/*.SAV)
	if [[ $3 == critical-mass ]]; then
		# Starting the scenario also writes the opening 2000 AD save.
		expected=2
		settings=$(tr -d '\r' <"$1/Conquests/conquests.ini")
		if ! grep -Fxq 'Faction0=1' <<<"$settings" ||
			! grep -Fxq 'Difficulty=7' <<<"$settings" ||
			! grep -Fxq 'Aggression=4' <<<"$settings" ||
			[[ ! -f "$1/Conquests/Saves/Auto/Conquests Autosave 2000 AD.SAV" ||
			   ! -f "$1/Conquests/Saves/Auto/Conquests Autosave 2001 AD.SAV" ]]; then
			echo "bench.sh: expected Rome on Sid, Most Aggressive, from 2000 to 2001 AD" >&2
			return 1
		fi
	fi
	if [[ ${#prefs} != 32 || ${#autosaves[@]} != "$expected" || ! -f ${autosaves[0]} ]] ||
		(( (2#$prefs & 0x018007f2) != 2 )); then
		echo "bench.sh: expected $expected autosave(s) and all animations and move displays off" >&2
		return 1
	fi
	# The log's wall clock brackets End Turn to the final hash. The game
	# clock includes simulated waits. The outer event loop (1003d430)
	# takes input, unlike the loop that discards keys during a notice.
	LC_ALL=C awk -F '[][]' -v key="$turn_key" '
		index($0, "autotest: key " key " ") && !start { start = $2 }
		/autotest: hash .* idle [0-9]+ms in 1003d430, cursor arrow/ { finish = $2 }
		END { if (!start || !finish) exit 1; printf "%.0f\n", (finish - start) * 1000 }
	' "$2"
}

# Bash's own timing, as macOS has no GNU time: wall and user seconds, in the
# locale's numbers.
TIMEFORMAT='%R %U'
sha256() { if command -v sha256sum >/dev/null; then sha256sum; else shasum -a 256; fi; }

median() { sort -g | awk '{v[NR] = $1} END {print v[int((NR + 1) / 2)]}'; }

# A failed session's log: its first errors, where a trap names its cause,
# then its end.
show_log() {
	grep -m 20 '] error ' "$1" >&2 || true
	echo '...' >&2
	tail -20 "$1" >&2
}

for s in "${sessions[@]}"; do
	scenario= save=
	hide=Conquests/Saves
	if $turns; then
		hashes=1 ini= seed=
		turn_script "$s"
	fi
	if [[ -z $scenario ]]; then
		line=$(awk -F'\t' -v s="$s" '$1 == s' <<<"$list")
		[[ -n $line ]] || { echo "bench.sh: no session $s" >&2; exit 2; }
		arg() { tr '\t' '\n' <<<"$line" | sed -n "s/^$1=//p"; }
		save=$(arg save)
		if ! $turns; then
			script=$(arg script) ini=$(arg ini) seed=$(arg seed) seeded=$(arg seeded)
			hashes=$(cut -f3 <<<"$line")
		fi
	else
		hide+=,Conquests/Scenarios,Civ3PTW/Scenarios,Scenarios
	fi
	walls=() users=()
	for ((r = 0; r < runs; r++)); do
		# The overlay as the golden master sets it up (set_up in
		# tools/tester/crates/golden/src/play.rs).
		overlay=$work/$s-$r
		mkdir -p "$overlay/Conquests"
		: >"$overlay/Conquests/HighScores.cv3"
		: >"$overlay/Conquests/CampaignRecord.hof"
		printf '[Conquests]\r\n' >"$overlay/Conquests/conquests.ini"
		if [[ -n $scenario ]]; then
			mkdir -p "$overlay/Conquests/Scenarios"
			cp "$repo/scenarios/$scenario" "$overlay/Conquests/Scenarios/"
		elif [[ -n $save ]]; then
			mkdir -p "$overlay/Conquests/Saves/Golden"
			cp "$repo/$save" "$overlay/Conquests/Saves/Golden/golden.SAV"
			printf 'Latest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' >>"$overlay/Conquests/conquests.ini"
		fi
		if [[ $ini == *";"* ]]; then
			IFS=';' read -r -a lines <<<"$ini"
		else
			read -r -a lines <<<"$ini"
		fi
		for l in "${lines[@]}"; do printf '%s\r\n' "$l" >>"$overlay/Conquests/conquests.ini"; done
		if [[ -n $seed ]]; then
			mkdir -p "$overlay/Conquests/Saves/Auto"
			for y in $seeded; do cp "$repo/$seed" "$overlay/Conquests/Saves/Auto/Conquests Autosave $y AD.SAV"; done
		fi
		times=$work/$s-$r.time
		if $turns; then export CIV3R_SETTINGS="$overlay/eightyshields.ini"; fi
		{ time env CIV3R_DETERMINISTIC=1 CIV3R_OVERLAY="$overlay" \
			CIV3R_OVERLAY_HIDE="$hide" \
			CIV3R_SCRIPT="$script" CIV3_DIR="$work/game" \
			SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_HEADLESS=1 \
			DBUS_SESSION_BUS_ADDRESS=disabled: DBUS_SYSTEM_BUS_ADDRESS=disabled: \
			"$exe" </dev/null >"$work/$s-$r.log" 2>&1; } 2>"$times" ||
			{ echo "bench.sh: $s failed:" >&2; show_log "$work/$s-$r.log"; exit 1; }
		if $turns; then
			wall=$(turn_ms "$overlay" "$work/$s-$r.log" "$s") ||
				{ echo "bench.sh: incomplete $s turn" >&2; show_log "$work/$s-$r.log"; exit 1; }
		else
			# The locale's decimal comma, where there is one.
			read -r wall user < <(tr , . <"$times")
			users+=("$user")
		fi
		walls+=("$wall")
		grep -oE '(value|screen) hash [0-9a-f]+' "$work/$s-$r.log" >"$work/$s-$r.hashes" || true
		# A value hash and a screen hash per `hash` step: fewer, and the
		# session ended before its script did.
		if (($(wc -l <"$work/$s-$r.hashes") != 2 * hashes)); then
			echo "bench.sh: $s left $(wc -l <"$work/$s-$r.hashes") hashes, not $((2 * hashes))" >&2
			show_log "$work/$s-$r.log"
			exit 1
		fi
		if $turns; then
			for autosave in "$overlay"/Conquests/Saves/Auto/*.SAV; do
				sha256 <"$autosave" >>"$work/$s-$r.hashes"
			done
		fi
		if ((r > 0)) && ! cmp -s "$work/$s-0.hashes" "$work/$s-$r.hashes"; then
			echo "bench.sh: $s's hashes differ between runs" >&2
			exit 1
		fi
	done
	if $turns; then
		printf '%s: turn %sms (median of %d; runs %s)\n' "$s" \
			"$(printf '%s\n' "${walls[@]}" | median)" "$runs" "${walls[*]}"
	else
		printf '%s: wall %ss user %ss (median of %d; walls %s)\n' "$s" \
			"$(printf '%s\n' "${walls[@]}" | median)" "$(printf '%s\n' "${users[@]}" | median)" \
			"$runs" "${walls[*]}"
	fi
	printf '%s: hashes %s\n' "$s" "$(sha256 <"$work/$s-0.hashes" | cut -c1-64)"
done
exit
}
