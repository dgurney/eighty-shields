# Verifies that a run whose game resolution changes (the `resize` step, as a
# window resize does) shows every screen as a run started at that size does:
# their screen hashes must be equal, and their value hashes where the map has
# shown the same tiles all along. The run started at the size takes a `resize`
# to its own size at the same step, which changes nothing but keeps the two
# runs' steps, and so their times, alike.
#
# The map's units and cities animate by what was shown and when, and the
# resize's own drawing takes game time: after a resize on the map, the screens
# compared show the sea, or tiles that neither run showed before the resize,
# and only the screen hashes are compared.
#
# Each case is a function case_<name>, run alone with -DCASE=<name>: the build
# registers every such function as its own test, so the cases run side by
# side.

string(RANDOM LENGTH 12 rand_tag)
set(work "${CMAKE_CURRENT_BINARY_DIR}/window_resize_test_${CASE}_${rand_tag}")
file(MAKE_DIRECTORY "${work}")

function(cleanup)
	file(REMOVE_RECURSE "${work}")
endfunction()

function(fail msg)
	cleanup()
	message(FATAL_ERROR "window_resize_test: ${msg}")
endfunction()

# Plays `script` from a start at width x height (pinned by GameWidth and
# GameHeight, as golden's watch mode pins them), the benchmark save ready to
# load; its log goes to `out_var`.
function(run_case name width height script out_var)
	set(overlay "${work}/${name}")
	file(MAKE_DIRECTORY "${overlay}/Conquests/Saves/Bench")
	file(COPY_FILE "${BENCH_SAVE}" "${overlay}/Conquests/Saves/Bench/bench.SAV")
	string(ASCII 13 cr)
	file(WRITE "${overlay}/Conquests/conquests.ini"
		"[Conquests]${cr}\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Bench\\bench${cr}\n")
	file(WRITE "${work}/${name}.ini" "[Display]\nGameWidth=${width}\nGameHeight=${height}\n")
	execute_process(
		COMMAND "${CMAKE_COMMAND}" -E env
			"SDL_VIDEO_DRIVER=offscreen"
			"SDL_AUDIO_DRIVER=dummy"
			"CIV3R_HEADLESS=1"
			"CIV3R_DETERMINISTIC=1"
			"CIV3_DIR=${CIV3_DIR}"
			"CIV3R_OVERLAY=${overlay}"
			"CIV3R_SETTINGS=${work}/${name}.ini"
			"CIV3R_SCRIPT=${script};quit"
			"${CIV3_EXE}"
		RESULT_VARIABLE rc
		OUTPUT_VARIABLE out
		ERROR_VARIABLE err)
	set(combined "${out}\n${err}")
	if(NOT rc EQUAL 0)
		fail("${name}: exited with ${rc}\n${combined}")
	endif()
	set(${out_var} "${combined}" PARENT_SCOPE)
endfunction()

# Fails unless `first` comes before `second` in the log.
function(expect_order name log first second)
	string(FIND "${log}" "${first}" a)
	string(FIND "${log}" "${second}" b)
	if(a EQUAL -1 OR b EQUAL -1 OR NOT a LESS b)
		fail("${name}: expected '${first}' before '${second}' in the log:\n${log}")
	endif()
endfunction()

# The hashes of `kind` (screen or value) the log's `hash` steps gave.
function(hashes log kind out_var)
	string(REGEX MATCHALL "autotest: ${kind} hash [0-9a-f]+" found "${log}")
	set(${out_var} "${found}" PARENT_SCOPE)
endfunction()

# Plays `script` started at `from` and resized to `to` by `resize_step`, and
# started at `to` with a resize to its own size there; their screen hashes
# (and value hashes with `values`) must be equal. `script` may hold @RESIZE@
# for where the resize is asked for. The resolution taken has `to`'s width
# rounded down to even, as the game's widths are. `log_var` gets the resized
# run's log.
function(compare name from_w from_h to_w to_h script values log_var)
	string(REPLACE "@RESIZE@" "resize ${to_w} ${to_h}" resized "${script}")
	run_case("${name}_resized" ${from_w} ${from_h} "${resized}" log_resized)
	run_case("${name}_fresh" ${to_w} ${to_h} "${resized}" log_fresh)
	set(kinds screen)
	if(values)
		list(APPEND kinds value)
	endif()
	foreach(kind IN LISTS kinds)
		hashes("${log_resized}" ${kind} resized_hashes)
		hashes("${log_fresh}" ${kind} fresh_hashes)
		list(LENGTH fresh_hashes n)
		if(n EQUAL 0)
			fail("${name}: no ${kind} hash in the log:\n${log_fresh}")
		endif()
		if(NOT resized_hashes STREQUAL fresh_hashes)
			fail("${name}: ${kind} hashes differ\n  resized: ${resized_hashes}\n  fresh:   ${fresh_hashes}")
		endif()
	endforeach()
	math(EXPR game_w "${to_w} / 2 * 2")
	if(NOT log_resized MATCHES "game resolution -> ${game_w}x${to_h}")
		fail("${name}: the resolution never changed:\n${log_resized}")
	endif()
	set(${log_var} "${log_resized}" PARENT_SCOPE)
endfunction()

# The benchmark save loaded at a screen of width x height, whose menu and
# Load dialog sit in its middle and whose summary popup's OK is 232 down;
# `under_popup` runs while the summary is shown. The mouse rests where the map
# neither scrolls nor shows a tip.
function(load_steps width height under_popup out_var)
	math(EXPR mx "(${width} - 1024) / 2")
	math(EXPR my "(${height} - 768) / 2")
	math(EXPR menu_x "287 + ${mx}")
	math(EXPR menu_y "425 + ${my}")
	math(EXPR ok_x "622 + ${mx}")
	math(EXPR ok_y "557 + ${my}")
	math(EXPR summary_x "726 + ${mx}")
	set(steps "click ${menu_x} ${menu_y};click ${menu_x} ${menu_y};wait idle;click ${ok_x} ${ok_y};wait idle")
	if(under_popup)
		string(APPEND steps ";${under_popup}")
	endif()
	string(APPEND steps ";click ${summary_x} 232;move 400 300;wait idle")
	set(${out_var} "${steps}" PARENT_SCOPE)
endfunction()

# On the map of a game at width x height: the map centred on open sea through
# the mini-map, the domestic advisor, a far city's screen from its list, the
# Civilopedia, the diplomacy screen's choice and the Inca's, and the command
# buttons' other layout (Backspace), each hashed with the mouse at rest. The
# city screen's production queue is left out: the city's units keep animating
# while it is open, and the resize's own drawing takes game time, so the two
# runs show different frames there.
function(game_steps width height out_var)
	math(EXPR sea_y "${height} - 35")
	math(EXPR city_x "420 + (${width} - 1600) / 2")
	math(EXPR city_y "390 + (${height} - 900) / 2")
	math(EXPR diplomacy_x "${width} - 22")
	math(EXPR diplomacy_y "${height} - 100")
	set(rest "move 400 300;wait idle;hash")
	set(steps "click 130 ${sea_y};wait idle;${rest}")
	string(APPEND steps ";key F1;wait idle;${rest}")
	string(APPEND steps ";click ${city_x} ${city_y};wait idle;${rest}")
	string(APPEND steps ";key ESCAPE;wait idle;key ESCAPE;wait idle;click 130 ${sea_y};wait idle")
	string(APPEND steps ";click 75 27;wait idle;${rest};key ESCAPE;wait idle")
	string(APPEND steps ";click ${diplomacy_x} ${diplomacy_y};wait idle;${rest}")
	string(APPEND steps ";key RETURN;wait idle;${rest};key ESCAPE;wait idle")
	string(APPEND steps ";key BACKSPACE;wait idle;${rest}")
	set(${out_var} "${steps}" PARENT_SCOPE)
endfunction()

# The main menu, growing, shrinking and to an odd width (taken as 1280).
set(menu_script "wait idle;@RESIZE@;wait idle;move 5 5;wait idle;hash")
function(case_menu_grow)
	compare(menu_grow 1024 768 1600 900 "${menu_script}" ON log)
endfunction()
function(case_menu_shrink)
	compare(menu_shrink 1600 900 1024 768 "${menu_script}" ON log)
endfunction()
function(case_menu_odd)
	compare(menu_odd 1024 768 1281 801 "${menu_script}" ON log)
endfunction()

# A resize at the menu, then the save loaded: the map has shown the same tiles
# in both runs, so their values are equal too.
function(case_menu_load)
	load_steps(1600 900 "" load)
	compare(menu_load 1024 768 1600 900 "wait idle;@RESIZE@;wait idle;${load};hash" ON log)
endfunction()

# A resize asked for while the loaded game's summary popup is shown, taken
# on the map once it closes: the popup's OK comes before the new resolution.
function(popup from_w from_h to_w to_h)
	load_steps(${from_w} ${from_h} "resize ${to_w} ${to_h}" load_resized)
	load_steps(${to_w} ${to_h} "resize ${to_w} ${to_h}" load_fresh)
	game_steps(${to_w} ${to_h} game)
	run_case("popup_${to_w}x${to_h}_resized" ${from_w} ${from_h} "wait idle;${load_resized};${game}" log_resized)
	run_case("popup_${to_w}x${to_h}_fresh" ${to_w} ${to_h} "wait idle;${load_fresh};${game}" log_fresh)
	hashes("${log_resized}" screen resized_hashes)
	hashes("${log_fresh}" screen fresh_hashes)
	if(NOT resized_hashes STREQUAL fresh_hashes)
		fail("popup ${from_w}x${from_h} to ${to_w}x${to_h}: screen hashes differ\n  resized: ${resized_hashes}\n  fresh:   ${fresh_hashes}")
	endif()
	math(EXPR summary_x "726 + (${from_w} - 1024) / 2")
	math(EXPR game_w "${to_w} / 2 * 2")
	expect_order("popup ${from_w}x${from_h} to ${to_w}x${to_h}" "${log_resized}" "autotest: click ${summary_x} 232" "game resolution -> ${game_w}x${to_h}")
endfunction()
function(case_popup_1600x900)
	popup(1024 768 1600 900)
endfunction()
function(case_popup_1024x768)
	popup(1600 900 1024 768)
endfunction()
function(case_popup_1281x801)
	popup(1024 768 1281 801)
endfunction()

# The save loaded, the map centred on the sea at the old size, then a resize
# on the map.
function(map from_w from_h to_w to_h)
	load_steps(${from_w} ${from_h} "" load_from)
	load_steps(${to_w} ${to_h} "" load_to)
	math(EXPR from_sea "${from_h} - 35")
	math(EXPR to_sea "${to_h} - 35")
	game_steps(${to_w} ${to_h} game)
	set(after "click 130 @SEA@;wait idle;move 400 300;wait idle;resize ${to_w} ${to_h};wait idle;${game}")
	string(REPLACE "@SEA@" ${from_sea} after_resized "${after}")
	string(REPLACE "@SEA@" ${to_sea} after_fresh "${after}")
	run_case("map_${to_w}x${to_h}_resized" ${from_w} ${from_h} "wait idle;${load_from};${after_resized}" log_resized)
	run_case("map_${to_w}x${to_h}_fresh" ${to_w} ${to_h} "wait idle;${load_to};${after_fresh}" log_fresh)
	hashes("${log_resized}" screen resized_hashes)
	hashes("${log_fresh}" screen fresh_hashes)
	if(NOT resized_hashes STREQUAL fresh_hashes)
		fail("map ${from_w}x${from_h} to ${to_w}x${to_h}: screen hashes differ\n  resized: ${resized_hashes}\n  fresh:   ${fresh_hashes}")
	endif()
endfunction()
function(case_map_1600x900)
	map(1024 768 1600 900)
endfunction()
function(case_map_1024x768)
	map(1600 900 1024 768)
endfunction()

# Resizes away and back leave the map where it was: the picture over the sea
# is the same after them.
function(case_map_stays)
	load_steps(1024 768 "" load)
	set(there_and_back "resize 1600 900;wait idle;resize 1281 801;wait idle;resize 1024 768;wait idle")
	run_case(map_stays 1024 768 "wait idle;${load};click 130 733;wait idle;move 400 300;wait idle;hash;${there_and_back};${there_and_back};move 400 300;wait idle;hash" log)
	hashes("${log}" screen stays_hashes)
	list(GET stays_hashes 0 before)
	list(GET stays_hashes 1 after)
	if(NOT before STREQUAL after)
		fail("map_stays: the map moved over resizes away and back\n  before: ${before}\n  after:  ${after}")
	endif()
endfunction()

# A resize asked for while the city screen is open is taken once it closes.
function(case_city_open)
	load_steps(1024 768 "" load)
	run_case(city_open 1024 768 "wait idle;${load};key F1;wait idle;click 132 324;wait idle;resize 1600 900;wait idle;key ESCAPE;wait idle" log)
	expect_order(city_open "${log}" "autotest: resize 1600 900" "autotest: key ESCAPE")
	expect_order(city_open "${log}" "autotest: key ESCAPE" "game resolution -> 1600x900")
endfunction()

if(NOT COMMAND case_${CASE})
	fail("no case '${CASE}' (pass -DCASE=<name> of a case_<name> function)")
endif()
cmake_language(CALL case_${CASE})
cleanup()
