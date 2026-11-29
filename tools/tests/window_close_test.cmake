# Verifies Alt+F4 / window close behaviour across the main menu, main map
# confirmation (cancel and confirm), open modal screens, and the AI turn.
#
# Each case is a function case_<name>, run alone with -DCASE=<name>: the build
# registers every such function as its own test, so the cases run side by
# side.

string(RANDOM LENGTH 12 rand_tag)
set(work "${CMAKE_CURRENT_BINARY_DIR}/window_close_test_${CASE}_${rand_tag}")
file(MAKE_DIRECTORY "${work}")

function(cleanup)
	file(REMOVE_RECURSE "${work}")
endfunction()

function(fail msg)
	cleanup()
	message(FATAL_ERROR "window_close_test: ${msg}")
endfunction()

function(setup_bench_overlay dir)
	file(MAKE_DIRECTORY "${dir}/Conquests/Saves/Bench")
	file(COPY_FILE "${BENCH_SAVE}" "${dir}/Conquests/Saves/Bench/bench.SAV")
	string(ASCII 13 cr)
	file(WRITE "${dir}/Conquests/conquests.ini"
		"[Conquests]${cr}\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Bench\\bench${cr}\n")
endfunction()

function(run_case name overlay script out_var)
	execute_process(
		COMMAND "${CMAKE_COMMAND}" -E env
			"SDL_VIDEO_DRIVER=offscreen"
			"SDL_AUDIO_DRIVER=dummy"
			"CIV3R_HEADLESS=1"
			"CIV3R_DETERMINISTIC=1"
			"CIV3_DIR=${CIV3_DIR}"
			"CIV3R_OVERLAY=${overlay}"
			"CIV3R_SCRIPT=${script}"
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

function(expect_contains name text needle)
	string(FIND "${text}" "${needle}" pos)
	if(pos EQUAL -1)
		fail("${name}: expected '${needle}' in log:\n${text}")
	endif()
endfunction()

function(expect_not_contains name text needle)
	string(FIND "${text}" "${needle}" pos)
	if(NOT pos EQUAL -1)
		fail("${name}: did not expect '${needle}' in log:\n${text}")
	endif()
endfunction()

# Main menu: closes immediately without confirmation.
function(case_main_menu)
	set(ov_menu "${work}/ov_menu")
	file(MAKE_DIRECTORY "${ov_menu}")
	run_case("main_menu" "${ov_menu}" "wait idle; close; wait 1000; hash; quit" log_menu)
	expect_contains("main_menu" "${log_menu}" "window closed; exiting")
	expect_not_contains("main_menu" "${log_menu}" "autotest: value hash")
endfunction()

set(load_bench "wait idle; click 287 425; click 287 425; wait idle; click 622 557; wait idle; click 726 232; wait idle")

# In-game: main map asks REALLYQUIT, cancels on No, ignores while popup /
# advisor / Civilopedia / city screen is open, and exits cleanly on Yes.
function(case_in_game)
	set(ov_game "${work}/ov_game")
	setup_bench_overlay("${ov_game}")
	set(game_script "${load_bench}; close; wait idle; close; wait 500; key RETURN; wait idle; key F1; wait idle; close; wait 500; key ESCAPE; wait idle; key ctrl+c; wait idle; close; wait 500; key ESCAPE; wait idle; click 612 330; click 612 330; wait idle; close; wait 500; key ESCAPE; wait idle; close; wait idle; key DOWN; key RETURN; wait 5000; hash")
	run_case("in_game" "${ov_game}" "${game_script}" log_game)
	expect_not_contains("in_game" "${log_game}" "window closed; exiting")
	expect_not_contains("in_game" "${log_game}" "autotest: value hash")
	if(NOT log_game MATCHES "autotest: key RETURN \\([^\n]*00605400 < 00611530")
		fail("in_game: REALLYQUIT popup was not open before key RETURN:\n${log_game}")
	endif()
	if(NOT log_game MATCHES "autotest: key F1 \\([^\n]*in 1003d430,")
		fail("in_game: cancelling REALLYQUIT did not return to main screen:\n${log_game}")
	endif()
	if(NOT log_game MATCHES "autotest: key DOWN \\([^\n]*00605400 < 00611530")
		fail("in_game: second close on main map did not open REALLYQUIT:\n${log_game}")
	endif()
endfunction()

# AI turn: close is ignored while the AI plays its turn.
function(case_ai_turn)
	set(ov_ai "${work}/ov_ai")
	setup_bench_overlay("${ov_ai}")
	run_case("ai_turn" "${ov_ai}" "${load_bench}; key shift+RETURN; wait 200; close; wait idle; quit" log_ai)
	expect_not_contains("ai_turn" "${log_ai}" "window closed; exiting")
	expect_contains("ai_turn" "${log_ai}" "autotest: quit")
endfunction()

if(NOT COMMAND case_${CASE})
	fail("no case '${CASE}' (pass -DCASE=<name> of a case_<name> function)")
endif()
cmake_language(CALL case_${CASE})
cleanup()
