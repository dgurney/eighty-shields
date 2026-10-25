#!/usr/bin/env bash
# Golden-master check: replays scripted sessions, most of them over saved
# games, in deterministic mode and prints game-state hashes, of memory and
# by value, and a hash of each game the game saves itself during a session
# (its autosaves). Identical
# builds give identical output; a change in game behaviour (e.g. after a recompiler fix, or
# when a recompiled function is replaced by hand-written code) changes it.
# The state hashes cover guest memory (including rendered DIB sections), so
# they are only comparable between runs on the same machine and library
# versions, and of the same release (Steam and GOG lay out memory
# differently). The value hashes cover the game's state as its typed views
# declare it, by value (civ3/state/value_hash.cpp), which does not depend on
# where memory is; they too are of one release, whose layouts they walk. A saved game is the game's state without most of that, so a
# function that allocates or lays out memory differently while the game
# behaves the same changes the state hashes but not the save. It is not free of
# memory noise either: some records carry memory the game never initialised
# (docs/re/saves.md, "What varies"), and the releases' saves differ there.
#
#   tools/tests/golden.sh [build dir [save dir]] > hashes.txt
#   diff baseline.txt hashes.txt
#
# With --watch first, the sessions play one at a time in a window, with
# sound, at the speed of a game played (CIV3R_WATCH), and --watch=battles,victory
# plays only those. They play the same game and print the same hashes.
# With a save dir, the saves are kept there as <session>.SAV, for
# tools/tests/savediff.py to show where they differ from a baseline's.
# With VALUE_DUMP_DIR set, each session writes the values its value hashes
# hash, with their paths, to <dir>/<session>/<n>_values.txt, for diffing.
# With GOLDEN_UNSET=ignore, a save hashes without the bytes the game saves
# without having set them (savediff.py --hash --unset, docs/re/saves.md,
# "What varies"), which a heap that lays out memory otherwise changes.
#
# The sessions:
# - benchmark: saves/benchmark_civ3complete.SAV, a late game (Steam). The
#   player ends the turn, the AI moves, and the player answers the advisors'
#   10 questions at the start of the next turn, after which the game
#   autosaves.
# - doomstacked: saves/doomstacked_gog.SAV (GOG, and Steam loads it too), a
#   late game with the AI winning a war with large stacks, whose AI turn runs
#   far more combat and AI code. The game autosaves when it ends.
# - newgame: Quick Start from the main menu, which generates a map. The
#   player founds a city, changes its production and citizens on the city
#   screen, automates the worker and plays on to 3750 BC, autosaving at the
#   start of each turn. The overlay starts with the rotation session's five
#   autosaves of another game, which the new game's start removes (#158).
# - idleworkers: saves/idle_workers_gog.SAV, whose end-of-turn wait runs the
#   path search of two idle automated workers on every pass of the turn loop
#   (#63), then the AI's turn.
# - victory: saves/hiewatha_close_to_score_win.SAV. The last turn ends in a
#   win on score; the session goes through the end-of-game screens (the
#   replay, demographics, victory status, Historical Ranking, Hall of Fame),
#   plays on and autosaves.
# - defeat: saves/doomstack_almost_dead.sav. The AI asks for an audience and
#   offers peace, which the player accepts, and on the next AI turn takes the
#   player's last city.
# - skirmish: saves/doomstacked_gog.SAV again. The player attacks with a
#   knight and moves into German territory, and ends the turn: Germany
#   demands the troops leave, the player asks for a right of passage, is
#   refused and apologises, and the AI plays its turn.
# - battles: saves/huns_fall_of_rome_battles.SAV, the "3 Fall of Rome"
#   scenario's Huns with Catapults and Marauders (collateral damage, which no
#   unit of the standard rules has) placed in debug mode next to Sassanid
#   Arbela and Byzantine Nisibis (#122). A Catapult is ordered to bombard
#   Arbela automatically (declaring war), another bombards an irrigated tile
#   with no units, a Marauder takes Arbela, whose governor the player keeps,
#   and another takes Nisibis, which, of size 1, is destroyed. Two turns end:
#   the automatic bombardment runs at the end of the second, when the
#   Catapult has moves again and, Arbela being the player's, no enemy next to
#   it cancels its orders.
# - amphibious: saves/huns_amphibious_marauder.SAV, the battles save with its
#   Marauders made amphibious with blitz in the save's own rules, one placed
#   in debug mode on the lake west of Singara and a Sassanid Spearman on land
#   next to it. The Marauder attacks the Spearman (declaring war): with
#   blitz, it gets the attack bonus of an amphibious attack from water in
#   the battle's odds, which no unit of a standard ruleset reaches (#123).
#   A turn ends.
# - government: saves/iroquois_democracy_war_weary.SAV, the idleworkers save
#   with the player made a Democracy at war with Egypt at a war weariness of
#   2000 and its palace's culture achievement cleared. At the end of the
#   turn the war weariness overthrows the Democracy (the production phase's
#   revolution) and the people offer to expand the palace (the palace's
#   upgrade, whose screen the session closes). Six turns of anarchy later,
#   during which Egypt takes Neapolis, the player chooses Republic (the end
#   of anarchy).
# - scenario: the "1 Mesopotamia" scenario of Conquests!, started from the
#   main menu as Egypt: its file has a map (WCHR, WMAP, TILE, CONT), its
#   start locations, cities and units and its players, so that every reader
#   of the scenario's sections runs (#160). A turn ends, autosaving at the
#   start of each.
# - rotation: saves/idle_workers_gog.SAV (1345 AD) again, with the overlay
#   starting with the autosaves of the five turns up to it, 1325 to 1345 AD,
#   copies of the save. A turn ends, and the game autosaves 1350 AD and
#   removes the autosave of five turns before, 1325 AD, by its name (#158):
#   the five that are left are hashed, and the session fails where 1325 AD
#   is still there.
# - campaign: saves/huns_victory_point_limit.SAV, the battles save with the
#   game's victory point limit lowered to 1. A Marauder takes Arbela and the
#   turn ends: the next starts with the Huns' Victory Point Victory, in a
#   campaign of Conquests! (Fall of Rome), whose win the campaigns' record
#   keeps and the Campaigns screen shows (#165). The session goes through the
#   end-of-game screens and back to the main menu.
#
# The sessions that load a save open it from a folder of its own, so that the
# install's saves don't affect the hashes. The sessions only save by
# autosaving: the Save dialog opens on the install's Saves folder, whose
# listing would affect them.
#
# With STACK_AUDIT_DIR set, each session of a stack audit build writes its log
# there as <session>.tsv (tools/tests/stack-audit.sh), and with HEAP_AUDIT_DIR
# its heap audit's log there as <session>.tsv.
# With VALUE_COVERAGE_DIR set, each session writes its hashed memory and what
# its value hashes cover to <dir>/<session> (CIV3R_STATE_DUMP,
# CIV3R_VALUE_COVERAGE), for `python -m recomp value-coverage`; with HEAP_AUDIT_DIR
# on a stack audit build, the live heap blocks as well.
# With COVERAGE_DIR set, each session of a coverage build writes its counts
# there as <session>.tsv (tools/tests/coverage.sh).
#
# Needs CIV3_DIR (the Civ3 Complete install the build was made from). Nothing in the install is
# modified: the save and all of the game's writes live in a temporary overlay.
# The sessions run at the same time, each in its own overlay, as many at once
# as tools/tests/slots.sh lets every script on the machine together.
# Bash reads a script as it runs it: as one command, this one is read
# whole first, so that editing it during a run does not change the run.
{
set -euo pipefail

watch=
if [[ ${1:-} == --watch || ${1:-} == --watch=* ]]; then
	watch=,
	[[ $1 == --watch=* ]] && watch=",${1#--watch=},"
	shift
fi
build=${1:-build}
saves=${2:-}
: "${CIV3_DIR:?set CIV3_DIR to the Civilization III Complete install}"
repo=$(cd "$(dirname "$0")/../.." && pwd)
source "$repo/tools/tests/slots.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

sha256() {
	if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

save_hash() {
	if [[ ${GOLDEN_UNSET:-} == ignore ]]; then
		python3 "$repo/tools/tests/savediff.py" --hash --unset "$1"
	else
		sha256 "$1"
	fi
}

# Whether --watch left the session `name` out.
skipped() {
	[[ -n $watch && $watch != , && $watch != *",$1,"* ]]
}

# Plays `script` as the session `name` in $work/<name>, over `save` unless
# it is empty, with an overlay that starts with the autosaves of the years
# `seeded` (copies of the idleworkers save) where it is given: in the
# background, or watched, one after another.
play() {
	if [[ -z $watch ]]; then
		play_session "$@" &
	elif ! skipped "$1"; then
		play_session "$@"
	fi
}

play_session() {
	local name=$1 save=$2 script=$3 seeded=${4:-} dir=$work/$1 display year
	# The overlay's own conquests.ini keeps the install's preferences out of the
	# run, and its "Latest Save" opens the Load dialog in a folder that holds only
	# this save, so the install's saves don't affect the hashes either. An empty
	# Hall of Fame (a line per score) hides the install's, and an empty
	# campaigns' record, which the game cannot map and so makes anew as it
	# starts (#165), the install's.
	mkdir -p "$dir/overlay/Conquests"
	[[ -n ${VALUE_DUMP_DIR:-} ]] && mkdir -p "$VALUE_DUMP_DIR/$name"
	[[ -n ${VALUE_COVERAGE_DIR:-} ]] && mkdir -p "$VALUE_COVERAGE_DIR/$name"
	: >"$dir/overlay/Conquests/HighScores.cv3"
	: >"$dir/overlay/Conquests/CampaignRecord.hof"
	if [[ -n $save ]]; then
		mkdir -p "$dir/overlay/Conquests/Saves/Golden"
		cp "$repo/$save" "$dir/overlay/Conquests/Saves/Golden/golden.SAV"
		printf '[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n' \
			>"$dir/overlay/Conquests/conquests.ini"
	else
		printf '[Conquests]\r\n' >"$dir/overlay/Conquests/conquests.ini"
	fi
	# The autosaves the overlay starts with, of these years AD.
	if [[ -n $seeded ]]; then
		mkdir -p "$dir/overlay/Conquests/Saves/Auto"
		for year in $seeded; do
			cp "$repo/saves/idle_workers_gog.SAV" "$dir/overlay/Conquests/Saves/Auto/Conquests Autosave $year AD.SAV"
		done
	fi
	display=(SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy)
	if [[ -n $watch ]]; then
		# The scripts click where the game's screen is 1024x768, as on the
		# offscreen display, whatever the window.
		printf '[Display]\nGameWidth=1024\nGameHeight=768\n' >"$dir/civ3remaster.ini"
		display=(CIV3R_WATCH=1 "CIV3R_SETTINGS=$dir/civ3remaster.ini")
	fi
	if ! in_slot env "${display[@]}" CIV3R_DETERMINISTIC=1 \
		CIV3R_OVERLAY="$dir/overlay" CIV3R_SCRIPT="$script" CIV3_DIR="$CIV3_DIR" \
		${STACK_AUDIT_DIR:+"CIV3R_STACK_AUDIT=$STACK_AUDIT_DIR/$name.tsv"} \
		${HEAP_AUDIT_DIR:+"CIV3R_HEAP_AUDIT=$HEAP_AUDIT_DIR/$name.tsv"} \
		${COVERAGE_DIR:+"CIV3R_COVERAGE=$COVERAGE_DIR/$name.tsv"} \
		${VALUE_DUMP_DIR:+"CIV3R_VALUE_DUMP=$VALUE_DUMP_DIR/$name"} \
		${VALUE_COVERAGE_DIR:+"CIV3R_VALUE_COVERAGE=$VALUE_COVERAGE_DIR/$name"} \
		${VALUE_COVERAGE_DIR:+"CIV3R_STATE_DUMP=$VALUE_COVERAGE_DIR/$name"} \
		"$build/Civ3Remaster" >"$dir/log" 2>&1; then
		echo "the game failed" >"$dir/error"
	fi
}

# Prints the hashes of the session `name` that play() ran: its state hashes,
# of which there must be `hashes`, each with its value hash, then those of its autosaves, of which
# there must be `autosaves` (one by default), and of the Hall of Fame and the
# campaigns' record that it left, but an empty one. A session that went otherwise
# prints what it has and fails.
failed=0
report() {
	local name=$1 hashes=$2 expected=${3:-1} dir=$work/$1 found autosaves k
	skipped "$name" && return
	if [[ -e $dir/error ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: $(cat "$dir/error")" >&2
		failed=1
		return
	fi
	found=$(grep -o '\(state\|value\) hash [0-9a-f]*' "$dir/log" || true)
	[[ -n $found ]] && sed "s/^/$name: /" <<<"$found"
	if [[ $(grep -c 'state hash' <<<"$found") -ne $hashes || $(grep -c 'value hash' <<<"$found") -ne $hashes ]]; then
		tail -20 "$dir/log" >&2
		echo "golden.sh: $name: expected $hashes state and value hashes" >&2
		failed=1
		return
	fi
	shopt -s nullglob
	autosaves=("$dir"/overlay/Conquests/Saves/Auto/*.SAV)
	shopt -u nullglob
	if [[ ${#autosaves[@]} -ne $expected ]]; then
		echo "golden.sh: $name: expected $expected autosaves, found ${#autosaves[@]}" >&2
		failed=1
		return
	fi
	for k in "${!autosaves[@]}"; do
		echo "$name: save $(save_hash "${autosaves[k]}") ${autosaves[k]##*/}"
		if [[ -n $saves ]]; then
			mkdir -p "$saves"
			if ((expected == 1)); then
				cp "${autosaves[k]}" "$saves/$name.SAV"
			else
				cp "${autosaves[k]}" "$saves/$name-$k.SAV"
			fi
		fi
	done
	for k in HighScores.cv3 CampaignRecord.hof; do
		[[ -s $dir/overlay/Conquests/$k ]] && echo "$name: file $(sha256 "$dir/overlay/Conquests/$k") $k"
	done
	return 0
}

# Fails where the session `name` left the autosave `file`, which it should
# have removed.
removed() {
	local name=$1 file=$2
	skipped "$name" && return
	if [[ -e $work/$name/overlay/Conquests/Saves/Auto/$file ]]; then
		echo "golden.sh: $name: $file is still there" >&2
		failed=1
	fi
}

# Main menu -> Load Game -> OK (on the preselected save) -> dismiss the
# summary, then end the turn and sample the state while the AI moves. The
# timed steps are the session's first version, whose hashes stay comparable;
# the steps after them wait for the game instead of guessing delays. The
# benchmark's autosave comes after the advisors' questions (Return answers each
# with its default). Coordinates are for the 1024x768 headless screen.
benchmark="2000 click 287 425;2500 click 287 425;4500 click 622 557"
benchmark+=";9000 hash;9000 click 726 232;11000 key shift+RETURN"
benchmark+=";12000 hash;20000 hash;30000 hash"
for _ in {1..10}; do benchmark+=";key RETURN;wait idle"; done
benchmark+=";hash;quit"
doomstacked="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
doomstacked+=";click 726 232;wait idle;hash;key shift+RETURN;wait idle;hash;quit"

# The sessions after these two wait for the game at every step. `load` opens
# the save and dismisses its summary, as doomstacked does; `returns n` presses
# Return n times, which ends the turn, answers the advisors and dialogs with
# their defaults and dismisses the map's messages.
load="wait idle;click 287 425;wait idle;click 287 425;wait idle;click 622 557;wait idle"
load+=";click 726 232;wait idle"
returns() {
	local steps= k
	for ((k = 0; k < $1; k++)); do steps+=";key RETURN;wait idle"; done
	echo "$steps"
}
# Quick Start, found the city (b, then Return takes the offered name), open
# it: choose Worker from the production menu, make the citizen an entertainer
# (clicking its tile), a tax collector (clicking its face) and put it on
# another tile, close the city, automate the worker (a).
newgame="wait idle;click 287 383;wait idle;click 287 383;wait idle;click 785 256;wait idle"
newgame+=";key b;wait idle;key RETURN;wait idle;click 512 372;wait idle"
newgame+=";click 963 560;wait idle;click 875 255;wait idle;click 640 318;wait idle"
newgame+=";click 486 460;wait idle;click 600 345;wait idle;key ESCAPE;wait idle;hash"
newgame+=";key a;wait idle$(returns 8);hash;quit"
# Mouse moves make the turn loop handle messages, each pass with the workers'
# path searches.
idleworkers="$load;hash;move 500 300;wait idle;move 510 310;wait idle$(returns 3);hash;quit"
# After the win: close the leaders' screen, skip to the end of the replay,
# close the next four screens (the Historical Ranking ignores clicks until its
# animation is over) and the Hall of Fame, and play on.
victory="$load;hash$(returns 7);click 1010 18;wait idle;wait 10000;click 628 407;wait idle"
for _ in {1..4}; do victory+=";click 988 742;wait idle;wait 10000"; done
victory+=";click 995 740;wait idle;click 360 224;wait idle;key RETURN;wait idle;hash;quit"
# Ends on the screen of the defeat.
defeat="$load;hash$(returns 11);wait 10000;hash;quit"
# Select the knight north of Cologne, attack the enemy horseman south-west of
# it with go-to (g), end the turn, ask for a right of passage, apologise.
skirmish="$load;click 258 168;wait idle;key g;wait idle;click 447 392;wait idle"
skirmish+=";key shift+RETURN;wait idle;click 465 508;wait idle$(returns 12);hash;quit"
# The units are picked from the menu of the tile's right-click (Activate ...).
# Catapult: automatic bombardment (shift+b) of Arbela, declare war (pick "I
# said DO IT", Return). Catapult: bombard (b) the irrigation south. Marauder:
# attack Arbela (g), keep it, close its city screen. Then the Marauder west
# of Nisibis attacks it, declaring war.
battles="$load;hash;click 510 373 right;wait idle;click 600 416;wait idle;key shift+b;wait idle"
battles+=";move 575 405;wait idle;click 575 405;wait idle;click 660 244;wait idle;key RETURN;wait idle"
battles+=";click 510 373 right;wait idle;click 600 433;wait idle;key b;wait idle"
battles+=";move 510 437;wait idle;click 510 437;wait idle"
battles+=";click 510 373 right;wait idle;click 600 450;wait idle;key g;wait idle"
battles+=";move 575 405;wait idle;click 575 405;wait idle$(returns 2);key ESCAPE;wait idle"
battles+=";click 125 300 right;wait idle;click 280 377;wait idle;key g;wait idle"
battles+=";move 575 345;wait idle;click 575 345;wait idle;click 660 244;wait idle$(returns 3)"
battles+=";key shift+RETURN;wait idle$(returns 6);key shift+RETURN;wait idle;hash;quit"
# The Marauder on the lake is the active unit: go to (g) the Spearman, declare
# war ("I said DO IT", Return), end the turn.
amphibious="$load;hash;key g;wait idle;move 574 341;wait idle;click 574 341;wait idle"
amphibious+=";click 660 244;wait idle;key RETURN;wait idle;key shift+RETURN;wait idle;hash;quit"

# End the turn: dismiss the revolution's message, accept the palace's
# expansion and close the palace. Six more turns of anarchy, the military
# advisor's news of Neapolis, and the wait while the turn shows the city's
# capture; then pick Republic and OK.
government="$load;hash;key RETURN;wait idle;key RETURN;wait idle;click 645 214;wait idle;click 992 36;wait idle;hash"
for _ in {1..7}; do government+=";key shift+RETURN;wait idle"; done
government+=";key RETURN;wait idle;move 500 300;wait idle;wait 20000;move 510 310;wait idle"
government+=";click 408 250;wait idle;click 644 305;wait idle;move 500 300;wait idle;hash;quit"

# Conquests!, OK on the list's first scenario (Mesopotamia), Egypt and OK on
# the player's set-up, close the scenario's introduction, end the turn.
scenario="wait idle;click 290 467;wait idle;click 290 467;wait idle;click 972 744;wait idle"
scenario+=";click 219 129;wait idle;click 968 740;wait idle;click 964 723;wait idle;hash"
scenario+=";key shift+RETURN;wait idle;hash;quit"

# The autosaves of the five turns up to the idleworkers save's, which the
# rotation session starts with, and the newgame session too.
seeded="1325 1330 1335 1340 1345"
rotation="$load$(returns 3);hash;quit"
# The Marauder that the battles session sends first takes Arbela (declaring
# war: "I said DO IT", Return; then keep the city and close it), the turn
# ends; close the win's messages and the leaders' screen, skip to the end of
# the replay, close the next three screens and the Campaigns screen, and
# leave for the main menu ("Good! I'm done!").
campaign="$load;hash;click 510 373 right;wait idle;click 600 450;wait idle;key g;wait idle"
campaign+=";move 575 405;wait idle;click 575 405;wait idle;click 660 244;wait idle$(returns 2);key ESCAPE;wait idle"
campaign+=";key shift+RETURN;wait idle;key shift+RETURN;wait idle$(returns 2);click 988 32;wait idle;wait 10000"
campaign+=";click 628 407;wait idle"
for _ in {1..3}; do campaign+=";click 988 742;wait idle;wait 10000"; done
campaign+=";click 995 740;wait idle;wait 5000;key RETURN;wait idle;hash;quit"

play benchmark saves/benchmark_civ3complete.SAV "$benchmark"
play doomstacked saves/doomstacked_gog.SAV "$doomstacked"
play newgame "" "$newgame" "$seeded"
play idleworkers saves/idle_workers_gog.SAV "$idleworkers"
play victory saves/hiewatha_close_to_score_win.SAV "$victory"
play defeat saves/doomstack_almost_dead.sav "$defeat"
play skirmish saves/doomstacked_gog.SAV "$skirmish"
play battles saves/huns_fall_of_rome_battles.SAV "$battles"
play amphibious saves/huns_amphibious_marauder.SAV "$amphibious"
play government saves/iroquois_democracy_war_weary.SAV "$government"
play scenario "" "$scenario"
play rotation saves/idle_workers_gog.SAV "$rotation" "$seeded"
play campaign saves/huns_victory_point_limit.SAV "$campaign"
wait
report benchmark 5
report doomstacked 2
report newgame 2 6
report idleworkers 2
report victory 2
report defeat 2
report skirmish 1
report battles 2 2
report amphibious 2
report government 3 5
report scenario 2 2
report rotation 1 5
report campaign 2 0
removed rotation "Conquests Autosave 1325 AD.SAV"
exit $failed
exit
}
