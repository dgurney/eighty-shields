cmake_minimum_required(VERSION 3.28)
# Windows takes its libraries from vcpkg (vcpkg.json, CMakePresets.json):
# static ones, so the executable can go into the install on its own.
if(CMAKE_HOST_WIN32 AND NOT DEFINED VCPKG_TARGET_TRIPLET)
	if("$ENV{PROCESSOR_ARCHITECTURE}" STREQUAL "ARM64")
		set(VCPKG_TARGET_TRIPLET arm64-windows-static-md CACHE STRING "")
	else()
		set(VCPKG_TARGET_TRIPLET x64-windows-static-md CACHE STRING "")
	endif()
endif()
project(civ3remaster LANGUAGES C CXX)
# tools/bundle-ios.sh makes the iOS app out of a plain executable.
if(IOS)
	set(CMAKE_MACOSX_BUNDLE OFF)
	enable_language(OBJCXX) # platform/src/window/haptic_ios.mm
endif()

# Install the repository's git hooks (tools/hooks/install.sh) in a git checkout
# when bash is available.
if(EXISTS "${CMAKE_SOURCE_DIR}/.git")
	find_program(CIV3_BASH bash)
	mark_as_advanced(CIV3_BASH)
	if(CIV3_BASH)
		execute_process(COMMAND "${CIV3_BASH}" "${CMAKE_SOURCE_DIR}/tools/hooks/install.sh" RESULT_VARIABLE hooks_result)
		if(NOT hooks_result EQUAL 0)
			message(WARNING "tools/hooks/install.sh failed (${hooks_result}): the repository's git hooks may be off")
		endif()
	endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Installation data for gameplay, rule tests, and packaging.
# Building Civ3Remaster itself needs no game files.
set(CIV3_DIR "${CMAKE_SOURCE_DIR}/game_gog" CACHE PATH "Civilization III Complete install directory")

# Network peers compare the source inputs key, independent of the build
# directory and host.
find_program(CIV3_IDENTITY_BASH bash HINTS "$ENV{ProgramFiles}/Git/bin")
mark_as_advanced(CIV3_IDENTITY_BASH)
# A build directory in the source tree that git doesn't ignore is part of the
# key, which each build's own output would then change.
file(RELATIVE_PATH binary_in_source "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}")
find_program(CIV3_IDENTITY_GIT git)
mark_as_advanced(CIV3_IDENTITY_GIT)
if(CIV3_IDENTITY_GIT AND NOT binary_in_source MATCHES "^\\.\\." AND NOT IS_ABSOLUTE "${binary_in_source}"
		AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
	execute_process(COMMAND "${CIV3_IDENTITY_GIT}" -C "${CMAKE_SOURCE_DIR}" check-ignore -q "${binary_in_source}/"
		RESULT_VARIABLE binary_ignored OUTPUT_QUIET ERROR_QUIET)
	if(NOT binary_ignored EQUAL 0)
		message(WARNING "The build directory ${CMAKE_BINARY_DIR} is in the source tree and not ignored by git: "
			"every build changes the build's inputs key (use a build*/ directory)")
	endif()
endif()
set(CIV3_IDENTITY_HEADER "${CMAKE_BINARY_DIR}/generated/net_identity.h")
add_custom_target(build_identity
	COMMAND "${CMAKE_COMMAND}" "-DBASH=${CIV3_IDENTITY_BASH}" "-DSOURCE=${CMAKE_SOURCE_DIR}"
		"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/src/net/net_identity.h.in" "-DOUT=${CIV3_IDENTITY_HEADER}"
		-P "${CMAKE_SOURCE_DIR}/cmake/BuildIdentity.cmake"
	BYPRODUCTS "${CIV3_IDENTITY_HEADER}"
	COMMENT "The build's identity"
	VERBATIM)
set(CIV3_VERSION_HEADER "${CMAKE_BINARY_DIR}/generated/build_version.h")
add_custom_target(build_version
	COMMAND "${CMAKE_COMMAND}" "-DGIT=${CIV3_IDENTITY_GIT}" "-DSOURCE=${CMAKE_SOURCE_DIR}"
		"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/src/core/build_version.h.in" "-DOUT=${CIV3_VERSION_HEADER}"
		-P "${CMAKE_SOURCE_DIR}/cmake/BuildVersion.cmake"
	BYPRODUCTS "${CIV3_VERSION_HEADER}"
	COMMENT "The build's version"
	VERBATIM)

# What builds share, in the user's cache: FFmpeg (cmake/FFmpeg.cmake), kept
# by what it is made from, so that other build directories and checkouts take
# it instead of making it again.
set(CIV3_CACHE_DIR "" CACHE PATH "Where builds keep what they share (default: civ3-remaster/ in the user's cache)")
if(CIV3_CACHE_DIR)
	set(CIV3_CACHE_ROOT "${CIV3_CACHE_DIR}")
elseif(DEFINED ENV{XDG_CACHE_HOME} AND NOT "$ENV{XDG_CACHE_HOME}" STREQUAL "")
	set(CIV3_CACHE_ROOT "$ENV{XDG_CACHE_HOME}/civ3-remaster")
elseif(CMAKE_HOST_WIN32)
	set(CIV3_CACHE_ROOT "$ENV{LOCALAPPDATA}/civ3-remaster")
else()
	set(CIV3_CACHE_ROOT "$ENV{HOME}/.cache/civ3-remaster")
endif()

option(CIV3_RELEASE "Optimise for the game's speed at the cost of build time (-O3 and LTO)" OFF)

# ccache, where it is installed, with paths relative to the build directory:
# the objects of checkouts and build directories at the same inputs are the
# same (the generated code is too), so a new worktree's build takes them
# from ccache instead of compiling them. CCACHE_BASEDIR makes the paths in
# the compiler's arguments relative, and the prefix maps those in the
# objects' debug information.
option(CIV3_CCACHE "Compile through ccache where it is installed" ON)
find_program(CCACHE ccache)
include(cmake/BuildSlots.cmake)
if(CIV3_CCACHE AND CCACHE AND NOT CMAKE_HOST_WIN32)
	set(ccache_base "${CMAKE_SOURCE_DIR}")
	cmake_path(IS_PREFIX ccache_base "${CMAKE_BINARY_DIR}" NORMALIZE under)
	while(NOT under)
		cmake_path(GET ccache_base PARENT_PATH ccache_base)
		cmake_path(IS_PREFIX ccache_base "${CMAKE_BINARY_DIR}" NORMALIZE under)
	endwhile()
	# The project's own cache, instead of the user's, which other projects
	# share and fill. One commit's objects for all five gate configurations
	# (GCC, Clang, their sanitizers) take about 0.8 GiB compressed, so 10 GiB
	# keeps a dozen such sets: several worktrees' recent commits.
	# Precompiled headers are cacheable only if ccache trusts that their
	# macros are those of the header's text, and only with each compiler's
	# flag below.
	set(CIV3_CCACHE_DIR "${CIV3_CACHE_ROOT}/ccache" CACHE PATH "ccache's directory for development builds")
	set(CIV3_CCACHE_SIZE "10G" CACHE STRING "Largest size of CIV3_CCACHE_DIR (ccache's max_size)")
	foreach(lang C CXX)
		set(CMAKE_${lang}_COMPILER_LAUNCHER "${CMAKE_COMMAND}" -E env "CCACHE_BASEDIR=${ccache_base}"
			"CCACHE_DIR=${CIV3_CCACHE_DIR}" "CCACHE_MAXSIZE=${CIV3_CCACHE_SIZE}"
			"CCACHE_SLOPPINESS=pch_defines,time_macros")
		if(CIV3_SLOT AND NOT CIV3_SLOT MATCHES "[ \t]")
			list(APPEND CMAKE_${lang}_COMPILER_LAUNCHER "CCACHE_PREFIX=${CIV3_SLOT}" "${CCACHE}")
		else()
			# ccache splits its prefix string on spaces.
			list(APPEND CMAKE_${lang}_COMPILER_LAUNCHER ${CIV3_SLOT} "${CCACHE}")
		endif()
	endforeach()
	file(RELATIVE_PATH source_from_build "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}")
	if(source_from_build STREQUAL "")
		set(source_from_build .)
	endif()
	# The last map that matches wins: the build directory may be in the
	# source tree.
	add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=${source_from_build}"
		"-ffile-prefix-map=${CMAKE_BINARY_DIR}=.")
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		add_compile_options(-fpch-preprocess)
	elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
		add_compile_options("SHELL:-Xclang -fno-pch-timestamp")
		# Clang's precompiled header names each header it read by its full
		# path, so one made in another checkout redefines everything that the
		# source then includes from this one. ccache would hand such a header
		# over, as it keys compiles by paths relative to the checkout: the
		# compiles that make or use the precompiled header are keyed by this
		# checkout's place too.
		set(civ3_pch_checkout "CIV3_PCH_CHECKOUT=\"${CMAKE_SOURCE_DIR}\"")
	endif()
endif()

set(CIV3_SANITIZER "none" CACHE STRING "Native instrumentation: none, address-undefined, or memory")
set_property(CACHE CIV3_SANITIZER PROPERTY STRINGS none address-undefined memory)
if(CIV3_SANITIZER STREQUAL "address-undefined")
	set(civ3_sanitize -fsanitize=address,undefined)
elseif(CIV3_SANITIZER STREQUAL "memory")
	if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"
			OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
			OR NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
		message(FATAL_ERROR "MemorySanitizer requires Clang on Linux")
	endif()
	set(civ3_sanitize -fsanitize=memory -fsanitize-memory-track-origins=2)
	include(cmake/MsanLibcxx.cmake)
elseif(NOT CIV3_SANITIZER STREQUAL "none")
	message(FATAL_ERROR "Unknown CIV3_SANITIZER: ${CIV3_SANITIZER}")
endif()
if(civ3_sanitize)
	add_compile_options(${civ3_sanitize} -fno-omit-frame-pointer -fno-sanitize-recover=all)
	add_link_options(${civ3_sanitize})
endif()

include(cmake/Dependencies.cmake)

# Optimise the game and platform code after adding third-party dependencies,
# so those libraries keep their own build settings.
if(CIV3_RELEASE)
	add_compile_options(-O3)
	include(CheckIPOSupported)
	check_ipo_supported(RESULT ipo OUTPUT ipo_error LANGUAGES C CXX)
	if(NOT ipo)
		message(FATAL_ERROR "CIV3_RELEASE needs link-time optimisation, which this toolchain lacks: ${ipo_error}")
	endif()
	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# Coverage records which game functions the golden master's sessions run.
option(CIV3_COVERAGE "Count calls of the hand-written functions" OFF)
# The warnings of the hand-written code, which fail the build: a warning
# there has hidden a bug that only one host's build compiles (an is_dir
# that called itself in the POSIX build).
option(CIV3_WERROR "Fail the build on warnings in hand-written code" ON)
# The game's classes are polymorphic, and their saved fields and pointers
# into them are found by offsetof, which GCC and Clang give for classes
# without virtual bases.
set(CIV3_WARNINGS -Wall -Wextra $<$<COMPILE_LANGUAGE:CXX>:-Wno-invalid-offsetof>)
if(CIV3_WERROR)
	list(APPEND CIV3_WARNINGS -Werror)
endif()
# Native symbols and proven wait tokens live in civ3/include/civ3/symbols.h
# and jgl/include/jgl/symbols.h. No game binaries or codegen are needed to configure.

# The original's constructors leave fields as they were: GCC must not drop
# the stores before a constructor runs as dead.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-lifetime-dse>)
endif()
# Never fuse multiplies and adds: GCC does it by default in GNU modes and Clang
# in all modes, and it would change the game's x87 arithmetic and the
# rasterised map lines.
add_compile_options(-ffp-contract=off)
# GCC spends most of its time on the game's code looking up whether memory
# accesses alias, while value numbering (GCC 16: 79% of advisor_tree.cpp's
# compile). Capping the lookups per access (default 1000) costs the game no
# speed and plays the same game (every session hash). A full build of the
# default configuration on 24 CPUs, without ccache:
#
#   cap        1000  400  200  100  50   25   10   5    2
#   wall s     149   119  95   79   69   63   57   52   52
#   CPU s      3190  2585 2039  1673 1438 1311 1163 1048 1043
#
# At 1 or 0 value numbering misses enough to give false
# -Wmaybe-uninitialized warnings, which fail the build; 10 keeps a margin
# from that for little more time than 5.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	add_compile_options(--param=sccvn-max-alias-queries-per-access=10)
endif()
if(WIN32)
	# The UCRT's warnings that the standard C functions are unsafe, and that
	# its POSIX names are deprecated.
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
	# The UCRT's sqrt returns x86's default NaN for negative numbers; without
	# errno to set, std::sqrt is the CPU's instruction, as fsqrt's model
	# expects (rc/guest.h, flib).
	add_compile_options(-fno-math-errno)
endif()

# Only x86-64 and ARM64 hosts are supported; other architectures have not been
# verified for NaN bit patterns and unaligned atomics.
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|aarch64|arm64|ARM64)$")
	message(FATAL_ERROR "Only x86-64 and ARM64 hosts are supported (this is ${CMAKE_SYSTEM_PROCESSOR}).")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
	message(WARNING "ARM64 Linux builds have run under qemu-user only; on hardware only macOS has (docs/ARCHITECTURE.md, \"Host CPU\").")
endif()

# What the game's arithmetic needs of any compiler: signed overflow wraps as x86's
# does (surface_render_text_run's has one that Clang otherwise folds away), and
# pow stays pow, which Clang otherwise turns into exp2 and another result. Not
# the platform's: its pixel loops have no use for either.
set(CIV3_GAME_FLAGS -fwrapv -fno-builtin-pow)
if(CIV3_SANITIZER STREQUAL "address-undefined")
	list(APPEND CIV3_GAME_FLAGS -fno-sanitize=signed-integer-overflow)
endif()
file(GLOB_RECURSE PLATFORM_SOURCES CONFIGURE_DEPENDS platform/src/*.cpp)
list(REMOVE_ITEM PLATFORM_SOURCES "${CMAKE_SOURCE_DIR}/platform/src/video/overlay.cpp")
include(cmake/Shaders.cmake)
include(cmake/RustPlatform.cmake)
add_library(platform STATIC ${PLATFORM_SOURCES})
add_dependencies(platform build_rust_platform)
if(IOS)
	target_sources(platform PRIVATE platform/src/window/haptic_ios.mm)
	set_source_files_properties(platform/src/window/haptic_ios.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
	target_link_libraries(platform PRIVATE "-framework UIKit")
endif()
target_include_directories(platform PUBLIC platform/include PRIVATE platform/src "${rust_target_dir}/cxxbridge")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	# A prefix replay's root takes a slot of the shared pool for each suffix
	# it plays beside the others (platform/src/core/prefix.cpp).
	target_sources(platform PRIVATE tools/slot/civ3_slot.c)
	set_source_files_properties(tools/slot/civ3_slot.c PROPERTIES COMPILE_DEFINITIONS CIV3_SLOT_LIBRARY)
	target_include_directories(platform PRIVATE tools/slot)
endif()
target_link_libraries(platform PUBLIC SDL3::SDL3 PRIVATE Threads::Threads rust_platform)
# The build's identity (net_identity.h) and commit hash (build_version.h),
# written by a step of every build, which only build_stamp's one object sees:
# a commit that changes nothing else rebuilds that object alone, and golden
# gate's reuse of results keys an executable by its other link inputs.
add_library(build_stamp STATIC platform/stamp/build_stamp.cpp)
target_include_directories(build_stamp PUBLIC platform/stamp PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(build_stamp build_identity build_version)
target_compile_options(build_stamp PRIVATE ${CIV3_WARNINGS})
target_link_libraries(platform PRIVATE build_stamp)
target_compile_options(platform PRIVATE ${CIV3_WARNINGS})

if(CIV3_DEBUG_OVERLAY)
	target_compile_definitions(platform PUBLIC CIV3R_DEBUG_OVERLAY)
	# These callbacks are reached from the Rust archive. Place their object
	# before both archives so a platform-only executable can resolve them.
	add_library(overlay_bridge OBJECT platform/src/video/overlay.cpp)
	add_dependencies(overlay_bridge build_rust_platform)
	target_include_directories(overlay_bridge PRIVATE platform/include platform/src "${rust_target_dir}/cxxbridge")
	target_compile_definitions(overlay_bridge PRIVATE CIV3R_DEBUG_OVERLAY)
	target_compile_options(overlay_bridge PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(platform INTERFACE "$<TARGET_OBJECTS:overlay_bridge>")
endif()

function(game_executable name)
	add_executable(${name} ${ARGN} src/main.cpp)
	if(WIN32)
		# The application manifest: UTF-8 narrow strings (src/win32/civ3remaster.manifest).
		target_sources(${name} PRIVATE src/win32/civ3remaster.manifest)
	endif()
	target_link_libraries(${name} PRIVATE platform ffmpeg SDL3::SDL3)
	target_compile_options(${name} PRIVATE ${CIV3_WARNINGS})
	# Exported symbols give backtraces readable function names.
	set_target_properties(${name} PROPERTIES ENABLE_EXPORTS ON)
endfunction()
game_executable(Civ3Remaster)
target_sources(Civ3Remaster PRIVATE src/game_start.cpp)
target_include_directories(Civ3Remaster PRIVATE civ3/include jgl/include)
foreach(module civ3 jgl)
	file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${module}/*.cpp")
	list(FILTER sources EXCLUDE REGEX "/${module}/(state|test)/")
	add_library(handwritten_${module} OBJECT ${sources})
	target_include_directories(handwritten_${module} PRIVATE civ3/include jgl/include
		${module}/include platform/include)
	target_compile_options(handwritten_${module} PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
	target_link_libraries(Civ3Remaster PRIVATE handwritten_${module})
endforeach()
target_precompile_headers(handwritten_civ3 PRIVATE <civ3/pch.h>)
if(civ3_pch_checkout)
	target_compile_definitions(handwritten_civ3 PRIVATE "${civ3_pch_checkout}")
endif()
target_link_libraries(Civ3Remaster PRIVATE platform)
# The golden master's state hash by value (civ3/state/value_hash.cpp), a
# testing aid that builds without overrides too: it walks the typed views,
# with the game's globals.
# The debug overlay's view of the game (civ3/state/debug_probe.cpp) builds
# with it, for the same reasons.
add_library(valuehash OBJECT civ3/state/value_hash.cpp civ3/state/debug_probe.cpp civ3/state/window_close.cpp civ3/state/code_identities.cpp)
target_include_directories(valuehash PRIVATE civ3/include jgl/include)
if(CIV3_DEBUG_OVERLAY)
	target_compile_definitions(valuehash PRIVATE CIV3R_DEBUG_OVERLAY)
endif()
target_link_libraries(valuehash PRIVATE platform)
target_compile_options(valuehash PRIVATE ${CIV3_WARNINGS})
target_link_libraries(Civ3Remaster PRIVATE valuehash)
if(CIV3_COVERAGE)
	target_compile_definitions(platform PRIVATE CIV3_COVERAGE)
	if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
		target_link_options(platform INTERFACE -fprofile-instr-generate)
		foreach(t handwritten_civ3 handwritten_jgl)
			target_compile_options(${t} PRIVATE -fprofile-instr-generate -fcoverage-mapping)
		endforeach()
	elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		target_link_options(platform INTERFACE --coverage)
		foreach(t handwritten_civ3 handwritten_jgl)
			target_compile_options(${t} PRIVATE --coverage)
		endforeach()
	else()
		message(FATAL_ERROR "CIV3_COVERAGE requires Clang or GCC")
	endif()
endif()

# Drop-in install: `cmake --install build --strip --prefix "<install>/Conquests"`
# puts the executable next to Civ3Conquests.exe.
install(TARGETS Civ3Remaster RUNTIME DESTINATION .)
# iOS: `ninja app` makes Civ3Remaster.app, which carries CIV3_DIR's
# install, and signs it for this build's SDK (tools/bundle-ios.sh, which
# also installs it on a device or simulator).
if(IOS)
	add_custom_target(app
		COMMAND "${CMAKE_SOURCE_DIR}/tools/bundle-ios.sh" "$<TARGET_FILE:Civ3Remaster>" "${CIV3_DIR}"
			"${CMAKE_BINARY_DIR}/Civ3Remaster.app"
		DEPENDS Civ3Remaster
		USES_TERMINAL
		VERBATIM)
# macOS: `ninja app` makes Civ3Remaster.app, which carries CIV3_DIR's install
# and runs from anywhere (tools/bundle-macos.sh).
elseif(APPLE)
	add_custom_target(app
		COMMAND "${CMAKE_SOURCE_DIR}/tools/bundle-macos.sh" "$<TARGET_FILE:Civ3Remaster>" "${CIV3_DIR}"
			"${CMAKE_BINARY_DIR}/Civ3Remaster.app"
		DEPENDS Civ3Remaster
		USES_TERMINAL
		VERBATIM)
endif()
# Linux: `ninja install-user` installs the build, a copy of CIV3_DIR's install,
# a desktop entry and the game's icon under ~/.local (tools/install-linux.sh).
if(UNIX AND NOT APPLE)
	add_custom_target(install-user
		COMMAND "${CMAKE_SOURCE_DIR}/tools/install-linux.sh" "$<TARGET_FILE:Civ3Remaster>" "${CIV3_DIR}"
		DEPENDS Civ3Remaster
		USES_TERMINAL
		VERBATIM)
endif()

# Unit tests (`ctest --test-dir build`), which run on the build's host: not
# for iOS, whose executables run only inside an app.
if(IOS)
	return()
endif()
enable_testing()
set(CIV3_CXX_COMPILER_ID "${CMAKE_CXX_COMPILER_ID}" CACHE INTERNAL "Compiler family for the golden gate")
# Disallow JSON in the tooling except for tool-mandated configuration files.
add_executable(json_ban_test tools/tests/json_ban.cpp)
add_test(NAME json_ban COMMAND json_ban_test "${CMAKE_SOURCE_DIR}")
add_test(NAME json_ban_self COMMAND json_ban_test --self-test)
# Keep the game layer from reaching the interface but through its boundary.
add_executable(ui_ban_test tools/tests/ui_ban.cpp)
add_test(NAME ui_ban COMMAND ui_ban_test "${CMAKE_SOURCE_DIR}")
add_test(NAME ui_ban_self COMMAND ui_ban_test --self-test)
# Keep the original's globals private to their files or in the owner structs.
add_executable(globals_check_test tools/tests/globals_check.cpp)
add_test(NAME globals_check COMMAND globals_check_test "${CMAKE_SOURCE_DIR}")
add_test(NAME globals_check_self COMMAND globals_check_test --self-test)
# Rule-logic unit tests: run game logic headless on real saves against
# expectations recorded from the original binary.
set(CIV3_RULE_TEST_SOURCES
	civ3/test/rules/combat_pilot_test.cpp
	civ3/test/rules/combat_test.cpp
	civ3/test/rules/city_test.cpp
	civ3/test/rules/trade_test.cpp
	civ3/test/rules/ai_test.cpp
	civ3/test/rules/jgl_test.cpp
	civ3/test/rules/network_test.cpp
	civ3/test/rules/scenario_test.cpp
	civ3/test/rules/engine_test.cpp
	civ3/test/rules/ui_screens_test.cpp
	civ3/test/rules/ui_lists_test.cpp
	civ3/test/rules/ui_misc_test.cpp
	civ3/test/rules/files_test.cpp
	civ3/test/rules/remaining_test.cpp
)
add_executable(rule_tests
	civ3/test/rules/runner.cpp
	src/game_start.cpp
	${CIV3_RULE_TEST_SOURCES}
)
target_include_directories(rule_tests PRIVATE
	${CMAKE_SOURCE_DIR}
	src
	civ3/include
	jgl/include
)
target_link_libraries(rule_tests PRIVATE
	handwritten_civ3 handwritten_jgl
	platform ffmpeg SDL3::SDL3
)
target_compile_options(rule_tests PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
# One test per shard of each group, so that ctest runs them side by side; each
# run has its own temporary overlay. A group runs as one shard unless
# CIV3_RULE_TEST_SHARDS gives it more (group:count), chosen so that no shard
# runs much longer than the others. A whole group's run checks that it ran
# each of the group's committed cases; a sharded group's rule_tests_<group>_cases
# checks that its shards did, together, once they have all passed.
# rule_tests_groups fails when the binary registers a group this list lacks,
# or a group's shards miss one of its tests.
set(CIV3_RULE_TEST_GROUPS ai ai_players ai_units city combat combat_pilot engine files jgl network remaining scenario trade
	ui_lists ui_misc ui_screens)
set(CIV3_RULE_TEST_SHARDS ai:30 ai_players:8 ai_units:5 city:15 combat:3 files:2 jgl:3 scenario:2 trade:10 ui_misc:2
	ui_screens:6)
set(rule_test_command rule_tests)
if(CIV3_SLOT)
	set(slot_test_command "${CIV3_SLOT}" --test)
	set(rule_test_command ${slot_test_command} $<TARGET_FILE:rule_tests>)
endif()
function(heavy_test_timeout name seconds)
	if(CIV3_SLOT)
		# Charge the test's time limit only after it gets a slot.
		set_tests_properties(${name} PROPERTIES TIMEOUT 0
			TIMEOUT_AFTER_MATCH "${seconds};civ3-slot: test started")
	else()
		set_tests_properties(${name} PROPERTIES TIMEOUT "${seconds}")
	endif()
endfunction()
foreach(group IN LISTS CIV3_RULE_TEST_GROUPS)
	set(shards 1)
	foreach(entry IN LISTS CIV3_RULE_TEST_SHARDS)
		if(entry MATCHES "^${group}:([0-9]+)$")
			set(shards ${CMAKE_MATCH_1})
		endif()
	endforeach()
	if(shards EQUAL 1)
		add_test(NAME rule_tests_${group} COMMAND ${rule_test_command} --repo "${CMAKE_SOURCE_DIR}"
			--game-dir "${CIV3_DIR}" --group=${group})
		# Rules may enter a modal loop if a fixture accidentally invokes the UI.
		heavy_test_timeout(rule_tests_${group} 600)
		continue()
	endif()
	set(seen_files)
	math(EXPR last "${shards} - 1")
	foreach(shard RANGE ${last})
		set(name rule_tests_${group}_${shard})
		set(seen "${CMAKE_BINARY_DIR}/rule_tests_seen/${group}_${shard}.txt")
		list(APPEND seen_files --covered "${seen}")
		add_test(NAME ${name} COMMAND ${rule_test_command} --repo "${CMAKE_SOURCE_DIR}" --game-dir "${CIV3_DIR}"
			--group=${group} --shard=${shard}/${shards} --seen "${seen}")
		set_tests_properties(${name} PROPERTIES FIXTURES_SETUP rule_tests_${group})
		heavy_test_timeout(${name} 600)
	endforeach()
	add_test(NAME rule_tests_${group}_cases COMMAND rule_tests --repo "${CMAKE_SOURCE_DIR}" --group=${group}
		${seen_files})
	set_tests_properties(rule_tests_${group}_cases PROPERTIES FIXTURES_REQUIRED rule_tests_${group} TIMEOUT 30)
	# The check itself, for the first sharded group: without its last shard's
	# cases, it must report the cases they had.
	if(NOT TEST rule_tests_cases_missing)
		list(REMOVE_AT seen_files -1 -2)
		add_test(NAME rule_tests_cases_missing COMMAND rule_tests --repo "${CMAKE_SOURCE_DIR}" --group=${group}
			${seen_files})
		set_tests_properties(rule_tests_cases_missing PROPERTIES FIXTURES_REQUIRED rule_tests_${group} TIMEOUT 30
			PASS_REGULAR_EXPRESSION "FAIL unexecuted expected entry: ${group} ")
	endif()
endforeach()
set(rule_groups_test "${CMAKE_SOURCE_DIR}/tools/tests/rule_groups_test.cmake")
add_test(NAME rule_tests_groups COMMAND ${CMAKE_COMMAND} "-DRULE_TESTS=$<TARGET_FILE:rule_tests>"
	"-DGROUPS=${CIV3_RULE_TEST_GROUPS}" "-DSHARDS=${CIV3_RULE_TEST_SHARDS}" -P "${rule_groups_test}")
set_tests_properties(rule_tests_groups PROPERTIES TIMEOUT 30)
# The check itself: with a group left out of the list, it must report it.
list(SUBLIST CIV3_RULE_TEST_GROUPS 1 -1 rule_groups_but_first)
add_test(NAME rule_tests_groups_missing COMMAND ${CMAKE_COMMAND} "-DRULE_TESTS=$<TARGET_FILE:rule_tests>"
	"-DGROUPS=${rule_groups_but_first}" "-DSHARDS=${CIV3_RULE_TEST_SHARDS}" -P "${rule_groups_test}")
set_tests_properties(rule_tests_groups_missing PROPERTIES TIMEOUT 30
	PASS_REGULAR_EXPRESSION "CIV3_RULE_TEST_GROUPS lists")
add_test(NAME jgl_exit_status COMMAND ${CMAKE_COMMAND}
	"-DRULE_TESTS=$<TARGET_FILE:rule_tests>" "-DCIV3_DIR=${CIV3_DIR}"
	-P "${CMAKE_SOURCE_DIR}/tools/tests/jgl_exit_test.cmake")
set_tests_properties(jgl_exit_status PROPERTIES TIMEOUT 30)
# The window tests, one test per case_<name> function of their scripts, so
# that their cases run side by side: window_close (closing the window on each
# screen) and window_resize (screens after a change of resolution against
# runs started at that size).
function(window_test_cases test seconds)
	set(script "${CMAKE_SOURCE_DIR}/tools/tests/${test}_test.cmake")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${script}")
	file(STRINGS "${script}" lines REGEX "^function\\(case_[a-z0-9_]+\\)")
	if(NOT lines)
		message(FATAL_ERROR "${script} defines no case_<name> function")
	endif()
	foreach(line IN LISTS lines)
		string(REGEX REPLACE "^function\\(case_([a-z0-9_]+)\\).*" "\\1" case "${line}")
		add_test(NAME ${test}_${case} COMMAND ${slot_test_command} ${CMAKE_COMMAND}
			"-DCIV3_EXE=$<TARGET_FILE:Civ3Remaster>" "-DCIV3_DIR=${CIV3_DIR}"
			"-DBENCH_SAVE=${CMAKE_SOURCE_DIR}/saves/benchmark_civ3complete.SAV" "-DCASE=${case}"
			-P "${script}")
		heavy_test_timeout(${test}_${case} ${seconds})
	endforeach()
endfunction()
window_test_cases(window_close 120)
window_test_cases(window_resize 120)
window_test_cases(remaster_settings 120)

# The 16-bit sprite draw's row copy (jgl/include/jgl/keyed.h).
add_executable(jgl_keyed_test jgl/test/keyed_test.cpp)
target_include_directories(jgl_keyed_test PRIVATE jgl/include)
target_compile_options(jgl_keyed_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME jgl_keyed COMMAND jgl_keyed_test)
add_executable(value_hash_test civ3/test/value_hash_test.cpp src/game_start.cpp)
target_include_directories(value_hash_test PRIVATE src civ3/include jgl/include)
target_link_libraries(value_hash_test PRIVATE valuehash handwritten_civ3 handwritten_jgl
	platform ffmpeg SDL3::SDL3)
target_compile_options(value_hash_test PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
add_test(NAME value_hash_pointers COMMAND value_hash_test "${CIV3_DIR}")

# The fixed-size text fields' copies (civ3/include/civ3/text.h) against the C calls they reproduce.
add_executable(civ3_text_test civ3/test/text_test.cpp)
target_include_directories(civ3_text_test PRIVATE civ3/include jgl/include)
target_link_libraries(civ3_text_test PRIVATE platform)
target_compile_options(civ3_text_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME civ3_text COMMAND civ3_text_test)
add_test(NAME civ3_text_overflow COMMAND ${CMAKE_COMMAND} "-DTEXT_TEST=$<TARGET_FILE:civ3_text_test>"
	-P "${CMAKE_SOURCE_DIR}/tools/tests/text_overflow_test.cmake")
add_executable(vfs_test platform/test/vfs_test.cpp)
target_link_libraries(vfs_test PRIVATE platform)
if(WIN32)
	# Its file names are UTF-8.
	target_sources(vfs_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME vfs COMMAND vfs_test)
add_executable(platform_file_test platform/test/file_test.cpp)
target_link_libraries(platform_file_test PRIVATE platform)
if(WIN32)
	target_sources(platform_file_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME platform_file COMMAND platform_file_test)
add_executable(platform_stream_test platform/test/stream_test.cpp)
target_link_libraries(platform_stream_test PRIVATE platform)
if(WIN32)
	target_sources(platform_stream_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME platform_stream COMMAND platform_stream_test)
add_executable(ini_test platform/test/ini_test.cpp)
target_link_libraries(ini_test PRIVATE platform)
add_test(NAME ini COMMAND ini_test)
add_executable(config_test platform/test/config_test.cpp)
target_link_libraries(config_test PRIVATE platform)
target_compile_options(config_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME config COMMAND config_test)
add_executable(gesture_test platform/test/gesture_test.cpp)
target_link_libraries(gesture_test PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,platform>")
target_compile_options(gesture_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME gesture COMMAND gesture_test)
# The network session (platform/net.h) and its backend's nodes, several in
# one process over 127.0.0.1, on the virtual clock.
add_executable(net_test platform/test/net_test.cpp)
target_include_directories(net_test PRIVATE platform/src/net)
target_link_libraries(net_test PRIVATE platform)
target_compile_options(net_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME net COMMAND net_test)
if(NOT CMAKE_CROSSCOMPILING)
	# Cargo links the unit-test executable itself and supplies its Rust sanitizer runtime.
	set(rust_test_env "CXX_${rust_env_target}=${CMAKE_CXX_COMPILER}")
	if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		# GCC on macOS builds the bridge against libstdc++, where Cargo's default
		# link uses the system compiler and libc++.
		list(APPEND rust_test_env "CARGO_TARGET_${rust_env_upper}_LINKER=${CMAKE_CXX_COMPILER}" "CXXSTDLIB=stdc++")
	endif()
	if(rust_instrument)
		list(APPEND rust_test_env "CARGO_TARGET_${rust_env_upper}_RUSTFLAGS=${rust_instrument} -Cforce-frame-pointers=yes")
		set(rust_test_panic -Zpanic-abort-tests)
	endif()
	set(rust_test_components net audio core io movie render2d window)
	if(CIV3_DEBUG_OVERLAY)
		list(APPEND rust_test_components overlay)
	endif()
	foreach(component IN LISTS rust_test_components)
		set(component_test_env ${rust_test_env})
		if(component STREQUAL "movie")
			list(APPEND component_test_env ${rust_ffmpeg_env})
		endif()
		add_test(NAME ${component}_rust COMMAND "${CMAKE_COMMAND}" -E env ${component_test_env}
			"${CIV3_CARGO}" ${rust_toolchain} test --locked --release --lib --target "${rust_target}"
			${rust_build_std} ${rust_test_panic} -p civ3-${component}
			--manifest-path "${rust_crate}/Cargo.toml" --target-dir "${rust_target_dir}/tests")
	endforeach()
	set_tests_properties(render2d_rust PROPERTIES ENVIRONMENT "CIV3_DIR=${CIV3_DIR}")
endif()
set_tests_properties(net PROPERTIES ENVIRONMENT "CIV3R_DETERMINISTIC=1")
add_executable(rounds_test platform/test/rounds_test.cpp)
target_include_directories(rounds_test PRIVATE platform/src "${rust_target_dir}/cxxbridge")
target_link_libraries(rounds_test PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,platform>")
target_compile_options(rounds_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME rounds COMMAND rounds_test)
add_executable(heap_test platform/test/heap_test.cpp)
target_link_libraries(heap_test PRIVATE platform)
add_test(NAME heap COMMAND heap_test)
add_test(NAME heap_double_release COMMAND ${CMAKE_COMMAND} "-DHEAP_TEST=$<TARGET_FILE:heap_test>"
	-P "${CMAKE_SOURCE_DIR}/platform/test/heap_double_release.cmake")
add_executable(instance_lock_test platform/test/instance_lock_test.cpp)
target_include_directories(instance_lock_test PRIVATE platform/src/core)
target_link_libraries(instance_lock_test PRIVATE platform)
target_compile_options(instance_lock_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME instance_lock COMMAND instance_lock_test)
add_executable(version_test platform/test/version_test.cpp)
target_link_libraries(version_test PRIVATE platform)
target_compile_options(version_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME version COMMAND version_test)
set_tests_properties(version PROPERTIES ENVIRONMENT "CIV3R_DETERMINISTIC=0")
add_test(NAME version_deterministic COMMAND version_test)
set_tests_properties(version_deterministic PROPERTIES ENVIRONMENT "CIV3R_DETERMINISTIC=1")
add_test(NAME build_version COMMAND ${CMAKE_COMMAND}
	"-DGIT=${CIV3_IDENTITY_GIT}" "-DSCRIPT=${CMAKE_SOURCE_DIR}/cmake/BuildVersion.cmake"
	"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/src/core/build_version.h.in"
	-P "${CMAKE_SOURCE_DIR}/tools/tests/build_version_test.cmake")
# Test the heavy lock watchdog/disk floor/drain on its own lock, and the
# git/Bash hooks and gate key on temporary repositories.
if(NOT WIN32)
	add_test(NAME heavy COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/heavy_test.sh")
	add_test(NAME hooks COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/hooks_test.sh")
endif()
if(CIV3_SLOT)
	add_test(NAME slots COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/slots_test.sh" "${CIV3_SLOT}")
	set_tests_properties(slots PROPERTIES TIMEOUT 120)
endif()
