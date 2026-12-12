#!/usr/bin/env bash
# Times the game's own work in golden-master sessions, for comparing builds'
# runtime speed.
# Each session plays headless and deterministic, as the golden master plays
# it, one at a time and RUNS times (5 by default), so that the runs don't
# share the CPUs. It prints each session's median wall and user CPU seconds,
# and its hashes, which must be the same for every build that plays the same
# game: a build whose hashes differ plays another game, whatever its speed.
#   tools/tests/bench.sh <build> [session ...]   (default: benchmark doomstacked hugeworld)
#
# The build is the game's executable, a directory that holds it, or a cargo
# target directory, whose release build it plays.
# The virtual clock of deterministic mode stands in for presentation waits,
# so the wall time measures the game's work.
# CIV3_DIR points to the game install. BENCH_KEEP=1 keeps the
# sessions' overlays and logs, in the folder it names.
{
set -euo pipefail

: "${1:?usage: $0 <build> [session ...]}"
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
if [[ $1 == --slots-held ]]; then
	shift
else
	source "$repo/tools/tests/heavy.sh"
	# Acquire before timing starts and keep the same reservation between runs.
	exec "$repo/tools/tests/tool.sh" golden slot --slots=all -- "$BASH" "$0" --slots-held "$@"
fi
build=$1
shift
sessions=("$@")
((${#sessions[@]})) || sessions=(benchmark doomstacked hugeworld)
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
list=$("$repo/tools/tests/tool.sh" golden list)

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
	line=$(awk -F'\t' -v s="$s" '$1 == s' <<<"$list")
	[[ -n $line ]] || { echo "bench.sh: no session $s" >&2; exit 2; }
	arg() { tr '\t' '\n' <<<"$line" | sed -n "s/^$1=//p"; }
	save=$(arg save) script=$(arg script) ini=$(arg ini) seed=$(arg seed) seeded=$(arg seeded)
	walls=() users=()
	for ((r = 0; r < runs; r++)); do
		# The overlay as the golden master sets it up (set_up in
		# tools/tester/crates/golden/src/play.rs).
		overlay=$work/$s-$r
		mkdir -p "$overlay/Conquests"
		: >"$overlay/Conquests/HighScores.cv3"
		: >"$overlay/Conquests/CampaignRecord.hof"
		printf '[Conquests]\r\n' >"$overlay/Conquests/conquests.ini"
		if [[ -n $save ]]; then
			mkdir -p "$overlay/Conquests/Saves/Golden"
			cp "$repo/$save" "$overlay/Conquests/Saves/Golden/golden.SAV"
			printf 'Latest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' >>"$overlay/Conquests/conquests.ini"
		fi
		for l in $ini; do printf '%s\r\n' "$l" >>"$overlay/Conquests/conquests.ini"; done
		if [[ -n $seed ]]; then
			mkdir -p "$overlay/Conquests/Saves/Auto"
			for y in $seeded; do cp "$repo/$seed" "$overlay/Conquests/Saves/Auto/Conquests Autosave $y AD.SAV"; done
		fi
		times=$work/$s-$r.time
		{ time env CIV3R_DETERMINISTIC=1 CIV3R_OVERLAY="$overlay" \
			CIV3R_OVERLAY_HIDE=Conquests/Saves,Conquests/Scenarios/Austria.biq \
			CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
			SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_HEADLESS=1 \
			DBUS_SESSION_BUS_ADDRESS=disabled: DBUS_SYSTEM_BUS_ADDRESS=disabled: \
			"$exe" </dev/null >"$work/$s-$r.log" 2>&1; } 2>"$times" ||
			{ echo "bench.sh: $s failed:" >&2; show_log "$work/$s-$r.log"; exit 1; }
		# The locale's decimal comma, where there is one.
		read -r wall user < <(tr , . <"$times")
		walls+=("$wall") users+=("$user")
		grep -oE '(value|screen) hash [0-9a-f]+' "$work/$s-$r.log" >"$work/$s-$r.hashes" || true
		# A value hash and a screen hash per `hash` step: fewer, and the
		# session ended before its script did.
		if (($(wc -l <"$work/$s-$r.hashes") != 2 * $(cut -f3 <<<"$line"))); then
			echo "bench.sh: $s left $(wc -l <"$work/$s-$r.hashes") hashes, not $((2 * $(cut -f3 <<<"$line")))" >&2
			show_log "$work/$s-$r.log"
			exit 1
		fi
		if ((r > 0)) && ! cmp -s "$work/$s-0.hashes" "$work/$s-$r.hashes"; then
			echo "bench.sh: $s's hashes differ between runs" >&2
			exit 1
		fi
	done
	printf '%s: wall %ss user %ss (median of %d; walls %s)\n' "$s" \
		"$(printf '%s\n' "${walls[@]}" | median)" "$(printf '%s\n' "${users[@]}" | median)" \
		"$runs" "${walls[*]}"
	printf '%s: hashes %s\n' "$s" "$(sha256 <"$work/$s-0.hashes" | cut -c1-64)"
done
exit
}
