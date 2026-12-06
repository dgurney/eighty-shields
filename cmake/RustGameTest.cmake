# A run of the game (the rust_game_* tests of CMakeLists.txt):
#
#   cmake -DGAME=<Civ3Remaster> -DCIV3_DIR=<install> -DSCRATCH=<dir>
#         -DCASE=start|usage|install -P RustGameTest.cmake

file(REMOVE_RECURSE "${SCRATCH}/${CASE}")
file(MAKE_DIRECTORY "${SCRATCH}/${CASE}")
set(ENV{SDL_VIDEO_DRIVER} offscreen)
set(ENV{SDL_AUDIO_DRIVER} dummy)
set(ENV{CIV3R_HEADLESS} 1)
set(ENV{CIV3R_DETERMINISTIC} 1)
set(ENV{CIV3R_OVERLAY} "${SCRATCH}/${CASE}/overlay")
set(ENV{CIV3R_SETTINGS} "${SCRATCH}/${CASE}/civ3remaster.ini")
if(CASE STREQUAL "start")
	# The game started on the install, to its first screen, and left by
	# the scripted session five seconds of game time in.
	set(ENV{CIV3R_SCRIPT} "5000 quit")
	set(arguments --game-dir "${CIV3_DIR}")
	set(status 0)
	set(expected "Civ3 Remaster build [0-9a-z]+, inputs key [0-9a-z]+, FFmpeg [^\n]+\n.*starting game at WinMain\n.*autotest: quit")
elseif(CASE STREQUAL "usage")
	set(arguments --fast)
	set(status 2)
	set(expected "unknown argument: --fast\nusage: Civ3Remaster \\[--game-dir")
elseif(CASE STREQUAL "install")
	# A folder without the game is refused before the platform starts.
	set(arguments --game-dir "${SCRATCH}/${CASE}")
	set(status 1)
	set(expected "conquests.biq not found in [^\n]+[/\\\\]${CASE}[/\\\\]Conquests\\.\n")
else()
	message(FATAL_ERROR "unknown case ${CASE}")
endif()
execute_process(COMMAND "${GAME}" ${arguments} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result STREQUAL status OR NOT output MATCHES "${expected}")
	message(FATAL_ERROR "${CASE}: exit ${result} (wanted ${status}), output:\n${output}")
endif()
file(REMOVE_RECURSE "${SCRATCH}/${CASE}")
message(STATUS "${CASE}: exit ${result}")
