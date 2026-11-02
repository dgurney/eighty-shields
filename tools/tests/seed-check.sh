#!/usr/bin/env bash
# Checks that map generation gives the same world for the same seed and
# settings with the hand-written functions as without them: generates a map
# for each of many seeds, each with other World Setup settings, with each
# pair of builds (one with overrides, one without, -DCIV3_OVERRIDES=OFF), and
# compares each pair's value hash after the start and the start's autosave
# without the bytes the game never set (savediff.py --hash --unset). The
# golden master generates six maps (newgame and the World Setup sessions of
# golden-sessions.sh); this plays as many as asked, so that a step's rarer
# branches (a landmass retried, a lake, a river turned back) are met.
#
#   tools/tests/seed-check.sh [--seeds=<n>] [--first=<k>] [<build with overrides> <build without>]...
#
# The seeds are the k-th to the (k + n - 1)-th (1 and 60 by default), and
# the k-th's settings are drawn from k: the world size, the barbarians, one
# of the land's nine pictures or Random, and the climate, temperature and
# age, or the one Random of all three. By default the pair is build and
# build-off, and the builds must be up to date. Prints a line per seed that a pair disagrees on, and exits 1 if one
# did or a session failed. With SEED_CHECK_KEEP set, the sessions' logs,
# overlays and results are kept in the directory it prints.
{
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
# Under the lock, which runs this again with the same arguments: before
# they are parsed.
source "$repo/tools/tests/heavy.sh"
seeds=60 first=1
while [[ ${1:-} == --* ]]; do
	case $1 in
	--seeds=*) seeds=${1#--seeds=} ;;
	--first=*) first=${1#--first=} ;;
	*)
		echo "usage: $0 [--seeds=<n>] [--first=<k>] [<build with overrides> <build without>]..." >&2
		exit 2
		;;
	esac
	shift
done
(($# == 0)) && set -- build build-off
if (($# % 2)); then
	echo "usage: $0 [--seeds=<n>] [--first=<k>] [<build with overrides> <build without>]..." >&2
	exit 2
fi
builds=("$@")
cached() { sed -n "s/^$2:[A-Z]*=//p" "$1/CMakeCache.txt"; }
for ((k = 0; k < $#; k += 2)); do
	if [[ $(cached "${builds[k]}" CIV3_OVERRIDES) == OFF || $(cached "${builds[k + 1]}" CIV3_OVERRIDES) != OFF ]]; then
		echo "seed-check.sh: ${builds[k]} must have overrides and ${builds[k + 1]} not" >&2
		exit 2
	fi
	if [[ $(cached "${builds[k]}" CIV3_DIR) != "$(cached "${builds[k + 1]}" CIV3_DIR)" ]]; then
		echo "seed-check.sh: ${builds[k]} and ${builds[k + 1]} are builds of different installs" >&2
		exit 2
	fi
done

# world() and returns() from the golden master's sessions, without them.
session() { :; }
source "$repo/tools/tests/golden-sessions.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
[[ -n ${SEED_CHECK_KEEP:-} ]] && trap - EXIT && echo "$work" >&2

# The settings of the seed k: world()'s arguments, from a hash of k.
settings() {
	local h=$(($1 * 2654435761 & 0xffffffff)) land climate
	land=$((h / 36 % 10)) climate=$((h / 360 % 4))
	((land == 9)) && land=r
	((climate == 3)) && climate=r
	echo "$((h % 6)) $((h / 6 % 6)) $land $climate $((h / 1440 % 3)) $((h / 4320 % 3)) $((h % 99991 + 1))"
}

# Plays the seed k with the build b in $work/<b>/<k>, and leaves there a
# line of its value hash and its autosave's hash, or of what failed.
play() {
	local b=$1 k=$2 dir=$work/$1/$2 save
	mkdir -p "$dir/overlay/Conquests"
	: >"$dir/overlay/Conquests/HighScores.cv3"
	: >"$dir/overlay/Conquests/CampaignRecord.hof"
	printf '[Conquests]\r\n' >"$dir/overlay/Conquests/conquests.ini"
	if ! env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$(world $(settings "$k"));quit" \
		CIV3_DIR="$(cached "${builds[b]}" CIV3_DIR)" "${builds[b]}/Civ3Remaster" >"$dir/log" 2>&1; then
		echo "the game failed" >"$dir/result"
		return
	fi
	save=$(echo "$dir"/overlay/Conquests/Saves/Auto/*.SAV)
	if [[ ! -f $save ]]; then
		echo "no autosave" >"$dir/result"
		return
	fi
	echo "$(grep -o 'value hash [0-9a-f]*' "$dir/log" | tr '\n' ' ')save $(python3 "$repo/tools/tests/savediff.py" --hash --unset "$save")" \
		>"$dir/result"
}

# No more sessions waiting than there are CPUs: a waiting shell each for
# hundreds of seeds and four builds is memory the games and a build need.
for b in "${!builds[@]}"; do
	for ((k = first; k < first + seeds; k++)); do
		while (($(jobs -rp | wc -l) >= civ3r_jobs)); do wait -n; done
		play "$b" "$k" &
	done
done
wait

failed=0
for ((b = 0; b < ${#builds[@]}; b += 2)); do
	differ=0
	for ((k = first; k < first + seeds; k++)); do
		on=$(cat "$work/$b/$k/result") off=$(cat "$work/$((b + 1))/$k/result")
		if [[ $on != "$off" || $on != value* ]]; then
			echo "seed $k (world $(settings "$k")): ${builds[b]}: $on; ${builds[b + 1]}: $off"
			differ=1 failed=1
		fi
	done
	((differ)) || echo "${builds[b]} and ${builds[b + 1]}: the same for seeds $first to $((first + seeds - 1))"
done
exit $failed
exit
}
