# End-to-end checks of the Remaster Settings popup (Preferences -> Remaster
# Settings): saving all four settings to civ3remaster.ini, cancelling without
# writing, and disabling UI Scale when GameWidth and GameHeight are both set.

string(RANDOM LENGTH 12 rand_tag)
set(work "${CMAKE_CURRENT_BINARY_DIR}/remaster_settings_test_${CASE}_${rand_tag}")
file(MAKE_DIRECTORY "${work}")

function(cleanup)
	file(REMOVE_RECURSE "${work}")
endfunction()

function(fail msg)
	cleanup()
	message(FATAL_ERROR "remaster_settings_test: ${msg}")
endfunction()

function(run_game ini_content script out_ini_var)
	set(overlay "${work}/overlay")
	file(MAKE_DIRECTORY "${overlay}")
	set(ini "${work}/civ3remaster.ini")
	if(NOT ini_content STREQUAL "")
		file(WRITE "${ini}" "${ini_content}")
	endif()
	execute_process(
		COMMAND "${CMAKE_COMMAND}" -E env
			"SDL_VIDEO_DRIVER=offscreen"
			"SDL_AUDIO_DRIVER=dummy"
			"CIV3R_HEADLESS=1"
			"CIV3R_DETERMINISTIC=1"
			"CIV3_DIR=${CIV3_DIR}"
			"CIV3R_OVERLAY=${overlay}"
			"CIV3R_SETTINGS=${ini}"
			"CIV3R_SCRIPT=${script};quit"
			"${CIV3_EXE}"
		RESULT_VARIABLE rc
		OUTPUT_VARIABLE out
		ERROR_VARIABLE err)
	if(NOT rc EQUAL 0)
		fail("${CASE}: exited with ${rc}\n${out}\n${err}")
	endif()
	file(READ "${ini}" text)
	set(${out_ini_var} "${text}" PARENT_SCOPE)
endfunction()

function(expect_contains text needle)
	string(FIND "${text}" "${needle}" pos)
	if(pos EQUAL -1)
		fail("${CASE}: expected '${needle}' in civ3remaster.ini:\n${text}")
	endif()
endfunction()

# Title -> Preferences -> Remaster Settings -> change all four settings -> OK.
function(case_save)
	set(initial "[Debug]\nUpdateRate=90\n")
	set(script "wait idle;click 287 593;wait idle;click 287 593;wait idle;click 140 738;wait idle")
	string(APPEND script ";click 360 328;wait idle;click 685 373;wait idle;click 580 444;wait idle")
	string(APPEND script ";click 685 425;wait idle;click 580 464;wait idle;click 360 462;wait idle;click 662 512;wait idle")
	run_game("${initial}" "${script}" saved)
	expect_contains("${saved}" "[General]\n")
	expect_contains("${saved}" "\nSkipIntro=1\n")
	expect_contains("${saved}" "\nFullscreen=1\n")
	expect_contains("${saved}" "\nScale=1.5\n")
	expect_contains("${saved}" "\nFilter=nearest\n")
	expect_contains("${saved}" "\nUpdateRate=90\n")
endfunction()

# Title -> Preferences -> Remaster Settings -> toggle settings -> Escape cancels.
function(case_cancel)
	set(initial "[General]\nSkipIntro=0\n[Display]\nFullscreen=0\nScale=1\nFilter=pixelart\n")
	set(script "wait idle;click 287 593;wait idle;click 287 593;wait idle;click 140 738;wait idle")
	string(APPEND script ";click 360 328;wait idle;click 360 462;wait idle;key ESCAPE;wait idle")
	run_game("${initial}" "${script}" saved)
	if(NOT saved STREQUAL initial)
		fail("case_cancel: civ3remaster.ini changed after cancel:\n${saved}")
	endif()
endfunction()

# When both GameWidth and GameHeight are set, Scale is disabled and preserved.
function(case_fixed_scale)
	set(initial "[Display]\nGameWidth=1024\nGameHeight=768\nScale=1.25\nFilter=pixelart\n")
	set(script "wait idle;click 287 593;wait idle;click 287 593;wait idle;click 140 738;wait idle")
	# Click where the disabled Scale picker is, then pick Linear filter and OK.
	string(APPEND script ";click 600 373;wait idle;click 580 444;wait idle")
	string(APPEND script ";click 685 425;wait idle;click 580 482;wait idle;click 662 512;wait idle")
	run_game("${initial}" "${script}" saved)
	expect_contains("${saved}" "\nGameWidth=1024\nGameHeight=768\n")
	expect_contains("${saved}" "\nScale=1.25\n")
	expect_contains("${saved}" "\nFilter=linear\n")
endfunction()

if(NOT COMMAND case_${CASE})
	fail("no case '${CASE}' (pass -DCASE=<name> of a case_<name> function)")
endif()
cmake_language(CALL case_${CASE})
cleanup()
