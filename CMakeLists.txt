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
	enable_language(OBJCXX) # platform/src/haptic_ios.mm
endif()

# The repository's git hooks (tools/hooks/install.sh, docs/testing.md, "The
# hooks"), in a git checkout where bash is: not in a copy without git.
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

# The game's own files are the input to the recompiler. Point this at a Civ3
# Complete install (the directory that contains Conquests/): by default the
# checkout's game_gog/ (tools/extract-gog.sh).
set(CIV3_DIR "${CMAKE_SOURCE_DIR}/game_gog" CACHE PATH "Civilization III Complete install directory")
set(CIV3_EXE "${CIV3_DIR}/Conquests/Civ3Conquests.exe")
set(CIV3_JGL "${CIV3_DIR}/Conquests/jgl.dll")
foreach(f ${CIV3_EXE} ${CIV3_JGL})
	if(NOT EXISTS "${f}")
		message(FATAL_ERROR "${f} not found; set CIV3_DIR to your Civ3 Complete install")
	endif()
endforeach()

# The recompiler's metadata was made from one Civ3Conquests.exe, GOG's.
set(CIV3_METADATA "${CMAKE_SOURCE_DIR}/tools/tester/data")
file(MD5 "${CIV3_EXE}" exe_md5)
# Its header holds the MD5's digits at offset 4 (tools/tester/crates/recomp/src/metadata.rs).
file(READ "${CIV3_METADATA}/Civ3Conquests.exe.meta" known_md5 OFFSET 4 LIMIT 32)
# file(READ) ends what it reads with a newline when it stops before the end.
string(STRIP "${known_md5}" known_md5)
if(NOT exe_md5 STREQUAL known_md5)
	message(FATAL_ERROR "${CIV3_EXE} (MD5 ${exe_md5}) is not the supported Civ3Conquests.exe: "
		"the GOG release of Civilization III Complete (Conquests 1.22), MD5 ${known_md5}")
endif()

# The build's identity, which a network session's peers compare (#88): the
# gate's inputs key of the source tree (tools/hooks/inputs-tree.sh --worktree:
# the same for a commit, a checkout with its content uncommitted and a copy
# without git), and the MD5s of the game binaries. The key is taken by a step
# of every build (cmake/BuildIdentity.cmake), so that a build edited without
# configuring again carries its own; the header changes only with it. Where
# bash or git is missing the key is "unknown", and a session refuses two such
# builds unless both players allow them (platform/src/net_node.cpp). Nothing
# of the host is in it: players on other platforms play together.
file(MD5 "${CIV3_JGL}" jgl_md5)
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
		"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/src/net_identity.h.in" "-DOUT=${CIV3_IDENTITY_HEADER}"
		"-DEXE_MD5=${exe_md5}" "-DJGL_MD5=${jgl_md5}" -P "${CMAKE_SOURCE_DIR}/cmake/BuildIdentity.cmake"
	BYPRODUCTS "${CIV3_IDENTITY_HEADER}"
	COMMENT "The build's identity"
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

# The release build's options, whose use is below. ccache is for development,
# and a release build never compiles through it: GCC finds no counts for a
# function in an object compiled through it with a profile (its relative
# paths), and LTO and every new profile change every object.
option(CIV3_RELEASE "Optimise for the game's speed at the cost of build time (-O3, LTO, and PGO unless CIV3_PGO is off)" OFF)
option(CIV3_PGO "In a release build, profile-guided optimisation from a profile that the build records" ON)
# The instrumented build that a release build makes in pgo-instrumented/ to
# record its profile, not for setting by hand.
option(CIV3_PGO_GENERATE "Instrument the build to record the release build's profile" OFF)
mark_as_advanced(CIV3_PGO_GENERATE)
set(civ3_release_build FALSE)
if(CIV3_RELEASE OR CIV3_PGO_GENERATE)
	set(civ3_release_build TRUE)
endif()

# ccache, where it is installed, with paths relative to the build directory:
# the objects of checkouts and build directories at the same inputs are the
# same (the generated code is too), so a new worktree's build takes them
# from ccache instead of compiling them. CCACHE_BASEDIR makes the paths in
# the compiler's arguments relative, and the prefix maps those in the
# objects' debug information.
# On by default except in a release build, which fails with it on rather than
# leave it out unasked: an existing build directory's CIV3_CCACHE stays on.
if(civ3_release_build)
	set(civ3_ccache_default OFF)
else()
	set(civ3_ccache_default ON)
endif()
option(CIV3_CCACHE "Compile through ccache where it is installed (development builds only)" ${civ3_ccache_default})
find_program(CCACHE ccache)
if(civ3_release_build)
	if(CIV3_CCACHE)
		message(FATAL_ERROR "CIV3_CCACHE is for development builds: a release build "
			"(CIV3_RELEASE, CIV3_PGO_GENERATE) needs -DCIV3_CCACHE=OFF")
	endif()
	# Nor through a launcher given by hand or a compiler that is ccache's
	# wrapper (a ccache directory on PATH).
	foreach(lang C CXX)
		get_filename_component(compiler "${CMAKE_${lang}_COMPILER}" REALPATH)
		if("${CMAKE_${lang}_COMPILER_LAUNCHER};$ENV{CMAKE_${lang}_COMPILER_LAUNCHER};${compiler}" MATCHES "ccache")
			message(FATAL_ERROR "A release build doesn't compile through ccache, which ${lang}'s compiler "
				"(${CMAKE_${lang}_COMPILER}) or launcher (CMAKE_${lang}_COMPILER_LAUNCHER) does: "
				"configure with the compiler itself and no launcher")
		endif()
	endforeach()
elseif(CIV3_CCACHE AND CCACHE AND NOT CMAKE_HOST_WIN32)
	set(ccache_base "${CMAKE_SOURCE_DIR}")
	cmake_path(IS_PREFIX ccache_base "${CMAKE_BINARY_DIR}" NORMALIZE under)
	while(NOT under)
		cmake_path(GET ccache_base PARENT_PATH ccache_base)
		cmake_path(IS_PREFIX ccache_base "${CMAKE_BINARY_DIR}" NORMALIZE under)
	endwhile()
	foreach(lang C CXX)
		set(CMAKE_${lang}_COMPILER_LAUNCHER "${CMAKE_COMMAND}" -E env "CCACHE_BASEDIR=${ccache_base}" "${CCACHE}")
	endforeach()
	file(RELATIVE_PATH source_from_build "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}")
	if(source_from_build STREQUAL "")
		set(source_from_build .)
	endif()
	# The last map that matches wins: the build directory may be in the
	# source tree.
	add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=${source_from_build}"
		"-ffile-prefix-map=${CMAKE_BINARY_DIR}=.")
endif()

include(cmake/Dependencies.cmake)

# The release build: longer builds for a faster game. CIV3_RELEASE compiles the
# game's code (generated, hand-written, HLE and platform, not the libraries
# of Dependencies.cmake) at -O3 with link-time optimisation, and with CIV3_PGO
# with profile-guided optimisation: the build makes an instrumented build of
# the same code in pgo-instrumented/, plays some of the golden master's
# sessions with it (tools/pgo-train.sh), and compiles every object with the
# profile they leave. A change to the code builds the instrumented game again,
# records the profile again, and so compiles every object again.
#
# What each part gives, measured on Linux x86-64 (GCC 16, Clang 23) with
# tools/tests/bench.sh: its sessions' wall seconds, the benchmark save's AI
# turns and the doomstacked war, which the training sessions leave out. Each
# PGO build here was trained on the six sessions of the AI's turns, battles
# and the end of a game alone. Every build played the same game (the same
# hashes, and the whole golden master's for the release).
#
#                    GCC                 Clang
#                    benchmark  doom     benchmark  doom
#   -O2 (default)    9.25       9.03     4.70       7.92
#   -O3              8.08       8.12     4.66       7.81
#   LTO              7.66       8.68     4.73       7.70
#   PGO              8.42       7.65     3.68       7.15
#   -O3 LTO          5.26       7.60     4.57       7.71
#   -O3 PGO          6.21       7.06     3.71       7.07
#   LTO PGO          6.75       6.85     3.54       7.03
#   -O3 LTO PGO      3.83       6.67     3.51       7.00
#
# GCC needs all three; Clang gains most from the profile, and -O3 with LTO
# add a little to it. The release, trained on tools/pgo-train.sh's sessions,
# against the default build (RelWithDebInfo), with hugeworld's map generation
# too:
#
#                    GCC                          Clang
#                    benchmark  doom  hugeworld   benchmark  doom  hugeworld
#   default          9.24       9.07  0.94        4.77       7.85  0.81
#   release          3.78       6.53  0.64        3.59       7.08  0.61
#
# The cost, on 24 CPUs: a release build from scratch takes about 140 s with
# GCC and 105 s with Clang, where the default build takes 37 s and 23 s (two
# builds, and the instrumented game playing the sessions). After a change,
# the instrumented build, the sessions and every object of the release run
# again, as the profile is of the code that changed.
set(CIV3_GENERATED_OPT -O2)
if(CIV3_RELEASE)
	set(CIV3_GENERATED_OPT -O3)
	add_compile_options(-O3)
	include(CheckIPOSupported)
	check_ipo_supported(RESULT ipo OUTPUT ipo_error LANGUAGES C CXX)
	if(NOT ipo)
		message(FATAL_ERROR "CIV3_RELEASE needs link-time optimisation, which this toolchain lacks: ${ipo_error}")
	endif()
	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()
if(CIV3_RELEASE AND CIV3_PGO AND NOT CIV3_PGO_GENERATE)
	set(civ3_pgo_use TRUE)
else()
	set(civ3_pgo_use FALSE)
endif()
if(civ3_pgo_use OR CIV3_PGO_GENERATE)
	# The instrumented game runs on the build's host and writes its profile at
	# exit, which runtime/src/thread.cpp does for GCC on Linux and for Clang;
	# its sessions are played with bash.
	#
	# An iOS build built on a Mac records its profile with a macOS build: the
	# instrumented build gets none of the iOS presets' settings (the system, its
	# SDK and deployment target), so it builds for the Mac with the same Apple
	# Clang. Both are arm64, and the code is the same but for a few platform
	# functions (haptic_ios.mm, SDL's own platform code), whose counts aren't in
	# the profile and which compile without it.
	if((CMAKE_CROSSCOMPILING AND NOT (IOS AND CMAKE_HOST_APPLE)) OR CMAKE_HOST_WIN32
			OR NOT (CMAKE_CXX_COMPILER_ID MATCHES "Clang"
				OR (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")))
		message(FATAL_ERROR "The release build's profile-guided optimisation needs Clang, or GCC on "
			"Linux, building for the machine it runs on (or for iOS on a Mac), not Windows: "
			"configure with -DCIV3_PGO=OFF")
	endif()
endif()
if(CIV3_PGO_GENERATE)
	# The instrumented executable writes its profile where it was built, under
	# pgo/, and runtime/src/thread.cpp writes it before process_exit's _Exit.
	set(civ3_pgo_dir "${CMAKE_BINARY_DIR}/pgo")
	add_compile_definitions(CIV3_PGO_GENERATE)
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		# Counters without atomics: a race between the game's threads costs a
		# count, while atomic ones make the instrumented sessions slower.
		add_compile_options("-fprofile-generate=${civ3_pgo_dir}" -fprofile-update=single)
		add_link_options("-fprofile-generate=${civ3_pgo_dir}" -Wl,-u,__gcov_dump)
	else()
		add_compile_options("-fprofile-generate=${civ3_pgo_dir}")
		add_link_options("-fprofile-generate=${civ3_pgo_dir}")
		if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
			add_link_options(-Wl,-u,__llvm_profile_write_file)
		endif()
	endif()
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND (civ3_pgo_use OR CIV3_PGO_GENERATE))
	# GCC names a function's counts after its object's path, which the prefix
	# makes relative to the build directory: the instrumented build and the
	# release are in different ones.
	add_compile_options("-fprofile-prefix-path=${CMAKE_BINARY_DIR}")
endif()
if(civ3_pgo_use)
	set(civ3_pgo_build "${CMAKE_BINARY_DIR}/pgo-instrumented")
	set(civ3_pgo_stamp "${CMAKE_BINARY_DIR}/pgo-profile.stamp")
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		set(civ3_pgo_profile "${CMAKE_BINARY_DIR}/pgo-profile")
		set(civ3_profdata "")
	else()
		set(civ3_pgo_profile "${CMAKE_BINARY_DIR}/pgo-profile.profdata")
		# Clang's raw profiles are merged by the llvm-profdata of its version:
		# beside the compiler, else on PATH, else Xcode's.
		get_filename_component(compiler "${CMAKE_CXX_COMPILER}" REALPATH)
		get_filename_component(compiler_dir "${compiler}" DIRECTORY)
		find_program(CIV3_LLVM_PROFDATA llvm-profdata HINTS "${compiler_dir}")
		if(NOT CIV3_LLVM_PROFDATA AND APPLE)
			execute_process(COMMAND xcrun -f llvm-profdata OUTPUT_VARIABLE xcrun_profdata
				OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
			if(xcrun_profdata)
				set(CIV3_LLVM_PROFDATA "${xcrun_profdata}" CACHE FILEPATH "" FORCE)
			endif()
		endif()
		if(NOT CIV3_LLVM_PROFDATA)
			message(FATAL_ERROR "The release build's profile-guided optimisation with Clang needs LLVM's "
				"llvm-profdata (or -DCIV3_PGO=OFF)")
		endif()
		set(civ3_profdata "${CIV3_LLVM_PROFDATA}")
	endif()

	# The instrumented build has this build's settings: its compiler and flags,
	# its options and where its libraries come from.
	set(civ3_pgo_args "")
	get_cmake_property(cache_vars CACHE_VARIABLES)
	foreach(v ${cache_vars})
		if(v MATCHES "^(CIV3_.*|CMAKE_(C|CXX|OBJCXX)_(COMPILER|FLAGS(_[A-Z]+)?)|CMAKE_BUILD_TYPE|CMAKE_TOOLCHAIN_FILE|CMAKE_PREFIX_PATH|CMAKE_MAKE_PROGRAM|FETCHCONTENT_.*|VCPKG_.*|.*_DIR)$"
				AND NOT v MATCHES "^(CIV3_RELEASE|CIV3_PGO|CIV3_PGO_GENERATE|CIV3_CCACHE|CIV3_LLVM_PROFDATA)$"
				AND NOT v MATCHES "^(CMAKE_.*_DIR|.*_BINARY_DIR|.*_SOURCE_DIR)$")
			get_property(type CACHE "${v}" PROPERTY TYPE)
			if(type STREQUAL "INTERNAL" OR type STREQUAL "STATIC")
				continue()
			endif()
			# Not this build's own folders, such as FetchContent's: the
			# instrumented build has its own.
			cmake_path(IS_PREFIX CMAKE_BINARY_DIR "${${v}}" NORMALIZE in_build)
			if(in_build)
				continue()
			endif()
			list(APPEND civ3_pgo_args "-D${v}:${type}=${${v}}")
		endif()
	endforeach()
	include(ExternalProject)
	ExternalProject_Add(civ3_pgo_instrumented
		SOURCE_DIR "${CMAKE_SOURCE_DIR}"
		BINARY_DIR "${civ3_pgo_build}"
		PREFIX "${CMAKE_BINARY_DIR}/pgo-instrumented-steps"
		CMAKE_GENERATOR "${CMAKE_GENERATOR}"
		CMAKE_CACHE_ARGS ${civ3_pgo_args} -DCIV3_RELEASE:BOOL=ON -DCIV3_PGO:BOOL=OFF
			-DCIV3_PGO_GENERATE:BOOL=ON -DCIV3_CCACHE:BOOL=OFF
		BUILD_COMMAND "${CMAKE_COMMAND}" --build "${civ3_pgo_build}" --target Civ3Remaster
		BUILD_ALWAYS ON
		BUILD_BYPRODUCTS "${civ3_pgo_build}/Civ3Remaster${CMAKE_EXECUTABLE_SUFFIX}"
		INSTALL_COMMAND ""
		USES_TERMINAL_CONFIGURE ON
		USES_TERMINAL_BUILD ON)
	add_custom_command(OUTPUT "${civ3_pgo_stamp}"
		COMMAND "${CMAKE_COMMAND}" -E env "CIV3_DIR=${CIV3_DIR}"
			bash "${CMAKE_SOURCE_DIR}/tools/pgo-train.sh" "${civ3_pgo_build}" "${civ3_pgo_profile}" ${civ3_profdata}
		COMMAND "${CMAKE_COMMAND}" -E touch "${civ3_pgo_stamp}"
		DEPENDS civ3_pgo_instrumented "${civ3_pgo_build}/Civ3Remaster${CMAKE_EXECUTABLE_SUFFIX}"
			"${CMAKE_SOURCE_DIR}/tools/pgo-train.sh" "${CMAKE_SOURCE_DIR}/tools/tests/bench.sh"
			"${CMAKE_SOURCE_DIR}/tools/tests/golden-sessions.txt"
		COMMENT "Recording the release build's profile with the instrumented game"
		USES_TERMINAL
		VERBATIM)
	add_custom_target(civ3_pgo_profile DEPENDS "${civ3_pgo_stamp}")

	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		# -fprofile-partial-training: what the sessions don't run keeps its
		# usual optimisation instead of being optimised for size.
		add_compile_options("-fprofile-use=${civ3_pgo_profile}" -fprofile-partial-training
			-Wno-missing-profile)
		add_link_options("-fprofile-use=${civ3_pgo_profile}" -fprofile-partial-training)
	else()
		add_compile_options("-fprofile-use=${civ3_pgo_profile}" -Wno-profile-instr-unprofiled)
		add_link_options("-fprofile-use=${civ3_pgo_profile}")
		if(APPLE)
			# An inline or template function that the objects inline into
			# differently before instrumenting it (civ3::detail::Native's
			# direct, a std::vector's destructor) has a different hash in
			# each object, and the profile has the counts of one. LLVM drops
			# the others' and skips the warning for functions in a comdat,
			# which is where ELF puts them; Mach-O has no comdats, so on macOS
			# every such function warns, and -Werror fails the build. The
			# profile is always recorded from the same code, so a mismatch
			# here is only ever that.
			add_compile_options("SHELL:-mllvm -no-pgo-warn-mismatch")
		endif()
	endif()
	# Every object is compiled from the profile: each target waits for it, and
	# each source compiles again when it changes. At the end of this file, when
	# all its targets are there.
	function(civ3_pgo_depend)
		get_property(targets DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY BUILDSYSTEM_TARGETS)
		foreach(t ${targets})
			get_target_property(type ${t} TYPE)
			if(NOT type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$")
				continue()
			endif()
			add_dependencies(${t} civ3_pgo_profile)
			get_target_property(sources ${t} SOURCES)
			list(FILTER sources EXCLUDE REGEX "\\$<")
			if(sources)
				set_property(SOURCE ${sources} APPEND PROPERTY OBJECT_DEPENDS "${civ3_pgo_stamp}")
			endif()
		endforeach()
	endfunction()
	cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL civ3_pgo_depend)
endif()

# The stack audit (docs/ARCHITECTURE.md, "Testing aids"): the recompiled code
# tells the runtime what it reads and writes, which notes reads of stack that
# nothing wrote since it was freed. Slow; for finding those reads only.
option(CIV3_STACK_AUDIT "Log reads of dead stack and of registers other functions left" OFF)
# Coverage (docs/ARCHITECTURE.md, "Testing aids"): every function counts its
# calls, which CIV3R_COVERAGE=<file> writes at exit, for finding the code
# the golden master's sessions run.
option(CIV3_COVERAGE "Count the calls of each recompiled and hand-written function" OFF)
# The shadow check (docs/ARCHITECTURE.md, "Testing aids"): the hand-written
# functions' originals are recompiled too, and each call of those that
# CIV3R_SHADOW names runs the original in a fork of the game and compares
# what the two leave (civ3/state/shadow.cpp). Slow where it shadows; for
# finding where a hand-written function differs in the golden master's
# sessions.
option(CIV3_SHADOW "Run the originals of chosen hand-written functions beside them and compare" OFF)
if(CIV3_SHADOW AND WIN32)
	message(FATAL_ERROR "CIV3_SHADOW needs fork(), which Windows lacks: build the shadow check on Linux or macOS.")
endif()
# The warnings of the hand-written code, which fail the build: a warning
# there has hidden a bug that only one host's build compiles (an is_dir
# that called itself in the POSIX build). The generated code is built
# without warnings (below).
option(CIV3_WERROR "Fail the build on warnings in hand-written code" ON)
set(CIV3_WARNINGS -Wall -Wextra)
if(CIV3_WERROR)
	list(APPEND CIV3_WARNINGS -Werror)
endif()
include(cmake/Recompile.cmake)

# Hand-written functions (civ3/) take the place of the recompiled ones that
# civ3/overrides.toml lists. Without them the game is all recompiled code,
# the reference that golden-master differences can be bisected against.
option(CIV3_OVERRIDES "Use the hand-written functions of civ3/ instead of the recompiled ones" ON)
# What the audits and coverage add to the code differs with the overrides, so
# their builds generate what one build needs. Otherwise the recompiler writes
# the code of both, most of it common to them (tools/tester/crates/recomp/src/emit.rs).
if(CIV3_STACK_AUDIT OR CIV3_COVERAGE OR CIV3_SHADOW)
	set(civ3_one_build TRUE)
else()
	set(civ3_one_build FALSE)
endif()
# jgl.dll's hand-written functions (jgl/) are listed in jgl/overrides.toml in
# the same way.
if(CIV3_OVERRIDES OR NOT civ3_one_build)
	recompile_module(civ3 "${CIV3_EXE}" "${CIV3_METADATA}/Civ3Conquests.exe.meta"
		OVERRIDES "${CMAKE_SOURCE_DIR}/civ3/overrides.toml")
	recompile_module(jgl "${CIV3_JGL}" "${CIV3_METADATA}/jgl.dll.meta"
		OVERRIDES "${CMAKE_SOURCE_DIR}/jgl/overrides.toml")
else()
	recompile_module(civ3 "${CIV3_EXE}" "${CIV3_METADATA}/Civ3Conquests.exe.meta"
		NAMES "${CMAKE_SOURCE_DIR}/civ3/overrides.toml")
	recompile_module(jgl "${CIV3_JGL}" "${CIV3_METADATA}/jgl.dll.meta"
		NAMES "${CMAKE_SOURCE_DIR}/jgl/overrides.toml")
endif()

# Never fuse multiplies and adds: GCC does it by default in GNU modes and Clang
# in all modes, and it would change the game's x87 arithmetic and the
# rasterised map lines.
add_compile_options(-ffp-contract=off)
if(WIN32)
	# The UCRT's warnings that the standard C functions are unsafe, and that
	# its POSIX names are deprecated.
	add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
	# The UCRT's sqrt returns x86's default NaN for negative numbers; without
	# errno to set, std::sqrt is the CPU's instruction, as fsqrt's model
	# expects (rc/guest.h, flib).
	add_compile_options(-fno-math-errno)
endif()

# rc/guest.h handles how ARM64 differs from x86-64 (NaN bit patterns,
# unaligned atomics); other hosts are unknown (docs/ARCHITECTURE.md, "Host CPU").
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|aarch64|arm64|ARM64)$")
	message(FATAL_ERROR "Only x86-64 and ARM64 hosts are supported (this is ${CMAKE_SYSTEM_PROCESSOR}).")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
	message(WARNING "ARM64 Linux builds have run under qemu-user only; on hardware only macOS has (docs/ARCHITECTURE.md, \"Host CPU\").")
endif()

# Generated code: always optimised, since even debug builds need playable
# speed. Its warnings are about patterns in the original machine code (unused
# labels and values), so they are silenced.
# What the game's arithmetic needs of any compiler: signed overflow wraps as x86's
# does (surface_render_text_run's has one that Clang otherwise folds away), and
# rc::f2xm1's pow stays pow, which Clang otherwise turns into exp2 and another
# result. Not the HLE's: its pixel loops have no use for either.
set(CIV3_GAME_FLAGS -fwrapv -fno-builtin-pow)
function(generated_library name)
	add_library(${name} OBJECT ${ARGN})
	target_include_directories(${name} PRIVATE runtime/include ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
	target_compile_options(${name} PRIVATE -w ${CIV3_GENERATED_OPT} -fno-strict-aliasing ${CIV3_GAME_FLAGS})
endfunction()
# The generated code in three parts (tools/tester/crates/recomp/src/emit.rs):
# what a build with the overrides and one without compile alike (the import
# thunks; with the overrides off and one build, every function); the build's
# module (its table of functions, and with the overrides the names of the
# hand-written functions and the dropped libraries' traps); and the recompiled
# originals with their table, which the build without overrides runs in their
# place.
generated_library(generated_shared ${CIV3_GENERATED_SOURCES} ${JGL_GENERATED_SOURCES})
# Compiled only for an executable that takes them.
generated_library(generated_module EXCLUDE_FROM_ALL ${CIV3_WITH_SOURCES} ${JGL_WITH_SOURCES})
if(CIV3_WITHOUT_SOURCES)
	generated_library(generated_originals EXCLUDE_FROM_ALL ${CIV3_WITHOUT_SOURCES} ${JGL_WITHOUT_SOURCES})
endif()

add_library(rcruntime STATIC
	runtime/src/audit.cpp
	runtime/src/coverage.cpp
	runtime/src/cpu.cpp
	runtime/src/dispatch.cpp
	runtime/src/loader.cpp
	runtime/src/log.cpp
	runtime/src/memory.cpp
	runtime/src/thread.cpp
)
target_include_directories(rcruntime PUBLIC runtime/include)
if(WIN32)
	# Host backtraces (runtime/src/thread.cpp).
	target_link_libraries(rcruntime PUBLIC dbghelp)
endif()
target_compile_options(rcruntime PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})

# The platform under the HLE and the hand-written code: the file system on
# the host's files and the INI files on it (platform/include/platform/).
file(GLOB PLATFORM_SOURCES CONFIGURE_DEPENDS platform/src/*.cpp)
if(NOT CIV3_DEBUG_OVERLAY)
	list(REMOVE_ITEM PLATFORM_SOURCES ${CMAKE_SOURCE_DIR}/platform/src/overlay.cpp)
endif()
add_library(platform STATIC ${PLATFORM_SOURCES})
# The long press's haptic tap.
if(IOS)
	target_sources(platform PRIVATE platform/src/haptic_ios.mm)
	set_source_files_properties(platform/src/haptic_ios.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
	target_link_libraries(platform PRIVATE "-framework UIKit")
endif()
target_include_directories(platform PUBLIC platform/include)
target_link_libraries(platform PUBLIC rcruntime SDL3::SDL3 PRIVATE tlsf miniaudio ffmpeg Freetype::Freetype Threads::Threads enet)
# The build's identity (net_identity.h), written by a step of every build.
target_include_directories(platform PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(platform build_identity)
target_compile_options(platform PRIVATE ${CIV3_WARNINGS})

file(GLOB HLE_SOURCES CONFIGURE_DEPENDS hle/src/*.cpp)
# An OBJECT library so the self-registering API implementations are never
# dropped by the linker.
add_library(hle OBJECT ${HLE_SOURCES})
target_include_directories(hle PUBLIC hle/include)
target_link_libraries(hle PUBLIC platform)
target_compile_options(hle PRIVATE ${CIV3_WARNINGS} -Wno-unused-parameter)
if(CIV3_DEBUG_OVERLAY)
	target_link_libraries(platform PRIVATE imgui)
	target_compile_definitions(platform PUBLIC CIV3R_DEBUG_OVERLAY)
endif()
include(cmake/Shaders.cmake)

function(game_executable name)
	add_executable(${name} ${ARGN} src/main.cpp)
	if(WIN32)
		# The application manifest: UTF-8 narrow strings (src/win32/civ3remaster.manifest).
		target_sources(${name} PRIVATE src/win32/civ3remaster.manifest)
	endif()
	target_link_libraries(${name} PRIVATE generated_shared hle rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype)
	target_include_directories(${name} PRIVATE ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
	target_compile_options(${name} PRIVATE ${CIV3_WARNINGS})
	# Exported symbols give trap backtraces the generated function names.
	set_target_properties(${name} PROPERTIES ENABLE_EXPORTS ON)
endfunction()
game_executable(Civ3Remaster)
if(CIV3_OVERRIDES OR civ3_one_build)
	target_link_libraries(Civ3Remaster PRIVATE generated_module)
else()
	target_link_libraries(Civ3Remaster PRIVATE generated_originals)
endif()
# The golden master's other half beside the game, sharing its objects: not
# built unless asked for by name (tools/tester/crates/golden).
if(CIV3_OVERRIDES AND NOT civ3_one_build)
	game_executable(Civ3RemasterWithout EXCLUDE_FROM_ALL)
	target_link_libraries(Civ3RemasterWithout PRIVATE generated_originals)
endif()
# Hand-written game code. It builds against rc/guest.h only, as it also runs
# in the recompiler's tester (civ3/include/civ3/guest/override.h), and the
# game's named globals and imports, which the recompiler writes to
# civ3_names.h.
if(CIV3_OVERRIDES)
	target_sources(Civ3Remaster PRIVATE src/game_start.cpp)
	target_include_directories(Civ3Remaster PRIVATE civ3/include)
	target_compile_definitions(Civ3Remaster PRIVATE CIV3_NATIVE_STARTUP)
	# The files are the recompiler's list, which the tester builds too; the
	# glob only makes adding or removing one configure again.
	file(GLOB_RECURSE civ3_files CONFIGURE_DEPENDS civ3/*.cpp)
	execute_process(COMMAND "${RECOMP}" handwritten-sources "${CMAKE_SOURCE_DIR}"
		OUTPUT_VARIABLE CIV3_SOURCES OUTPUT_STRIP_TRAILING_WHITESPACE
		RESULT_VARIABLE rv)
	if(NOT rv EQUAL 0)
		message(FATAL_ERROR "listing the hand-written sources failed")
	endif()
	string(REPLACE "\n" ";" CIV3_SOURCES "${CIV3_SOURCES}")
	add_library(handwritten OBJECT ${CIV3_SOURCES})
	target_include_directories(handwritten PRIVATE runtime/include civ3/include platform/include ${RECOMP_OUT}/civ3)
	target_precompile_headers(handwritten PRIVATE <civ3/pch.h>)
	target_compile_options(handwritten PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
	target_link_libraries(Civ3Remaster PRIVATE handwritten platform)
	# jgl.dll's, which builds against its own names (jgl_names.h), not the
	# exe's.
	file(GLOB_RECURSE jgl_files CONFIGURE_DEPENDS jgl/*.cpp)
	execute_process(COMMAND "${RECOMP}" handwritten-sources "${CMAKE_SOURCE_DIR}" jgl.dll
		OUTPUT_VARIABLE JGL_SOURCES OUTPUT_STRIP_TRAILING_WHITESPACE
		RESULT_VARIABLE rv)
	if(NOT rv EQUAL 0)
		message(FATAL_ERROR "listing jgl.dll's hand-written sources failed")
	endif()
	string(REPLACE "\n" ";" JGL_SOURCES "${JGL_SOURCES}")
	add_library(handwritten_jgl OBJECT ${JGL_SOURCES})
	target_include_directories(handwritten_jgl PRIVATE runtime/include civ3/include jgl/include platform/include ${RECOMP_OUT}/jgl)
	target_compile_options(handwritten_jgl PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
	target_link_libraries(Civ3Remaster PRIVATE handwritten_jgl)
endif()
# The golden master's state hash by value (civ3/state/value_hash.cpp), a
# testing aid that builds without overrides too: it walks the typed views,
# with the game's globals.
# The debug overlay's view of the game (civ3/state/debug_probe.cpp) builds
# with it, for the same reasons.
add_library(valuehash OBJECT civ3/state/value_hash.cpp civ3/state/debug_probe.cpp)
target_include_directories(valuehash PRIVATE civ3/include hle/include ${RECOMP_OUT}/civ3)
if(CIV3_DEBUG_OVERLAY)
	target_compile_definitions(valuehash PRIVATE CIV3R_DEBUG_OVERLAY)
endif()
target_link_libraries(valuehash PRIVATE platform)
target_compile_options(valuehash PRIVATE ${CIV3_WARNINGS})
target_link_libraries(Civ3Remaster PRIVATE valuehash)
if(TARGET Civ3RemasterWithout)
	target_link_libraries(Civ3RemasterWithout PRIVATE valuehash)
endif()
# The game's code and everything that touches guest memory under it, and so
# the tests that link the runtime.
if(CIV3_STACK_AUDIT)
	target_compile_definitions(rcruntime PUBLIC RC_STACK_AUDIT)
	target_compile_definitions(generated_shared PRIVATE RC_STACK_AUDIT)
	target_compile_definitions(generated_module PRIVATE RC_STACK_AUDIT)
	if(CIV3_OVERRIDES)
		target_compile_definitions(handwritten PRIVATE RC_STACK_AUDIT)
		target_compile_definitions(handwritten_jgl PRIVATE RC_STACK_AUDIT)
	endif()
endif()
if(CIV3_COVERAGE AND CIV3_OVERRIDES)
	target_compile_definitions(handwritten PRIVATE CIV3_COVERAGE)
	target_compile_definitions(handwritten_jgl PRIVATE CIV3_COVERAGE)
endif()
if(CIV3_SHADOW AND CIV3_OVERRIDES)
	target_compile_definitions(handwritten PRIVATE CIV3_SHADOW)
	target_compile_definitions(handwritten_jgl PRIVATE CIV3_SHADOW)
	# The paths of the original's copy (rc::in_shadow_copy), in the runtime,
	# the platform and the HLE.
	target_compile_definitions(rcruntime PUBLIC CIV3_SHADOW)
	add_library(shadow OBJECT civ3/state/shadow.cpp civ3/state/shadow_known.cpp)
	target_include_directories(shadow PRIVATE civ3/include hle/include ${RECOMP_OUT}/civ3)
	target_link_libraries(shadow PRIVATE rcruntime platform SDL3::SDL3)
	target_compile_options(shadow PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(Civ3Remaster PRIVATE shadow)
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
# The build with overrides compiles no recompiled function of either module,
# the dropped libraries' functions that data holds are waived, and the
# hand-written code's declarations, needed_by and proven waits bear out
# overrides.toml (recomp report --check).
add_test(NAME report_check COMMAND "${RECOMP}" report "${CIV3_EXE}" --check)
add_test(NAME report_check_jgl COMMAND "${RECOMP}" report "${CIV3_JGL}" --check)
# The strings and constants that hand-written code holds in source are the
# images' bytes (civ3/include/civ3/guest/literal.h).
if(CIV3_OVERRIDES)
	add_test(NAME source_literals COMMAND Civ3Remaster --game-dir "${CIV3_DIR}" --check-literals)
endif()
# The tester's limits and narrowed inputs cite the game's code that bounds them,
# or are the baseline's from before the check (recomp evidence, #391), and its
# reached marks the code that reaches their values (#393).
add_test(NAME evidence COMMAND "${RECOMP}" evidence "${CIV3_EXE}" "${CIV3_JGL}")
# One name per address and one address per name, in overrides.toml, the
# metadata, the tester's tables and the hand-written code's constants (recomp
# names, tools/tester/crates/recomp/src/unique.rs).
add_test(NAME names_unique COMMAND "${RECOMP}" names "${CIV3_EXE}")
# The generated data files (kept.toml, ranges.bin, the .meta files) are their
# generators' (recomp sealed), and git merges them with their generators
# (tools/hooks/merge-driver), as a temporary repository shows (#398).
add_test(NAME sealed COMMAND "${RECOMP}" sealed)
if(NOT WIN32)
	add_test(NAME merge_drivers COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/merge_test.sh" "${RECOMP}" "${CIV3_EXE}")
	set_tests_properties(merge_drivers PROPERTIES LABELS original_reference)
endif()
# The second gate runs independently of these checks on the original images
# and recompiler metadata. Keep them in the differential gate until #445.
set_tests_properties(report_check report_check_jgl evidence names_unique sealed
	PROPERTIES LABELS original_reference)
if(CIV3_OVERRIDES)
	set_tests_properties(source_literals PROPERTIES LABELS original_reference)
endif()
# Hand-written code writes guest memory with the host's functions only through
# the helpers that tell the audits (#368).
add_executable(raw_writes_test tools/tests/raw_writes.cpp)
add_test(NAME raw_writes COMMAND raw_writes_test "${CMAKE_SOURCE_DIR}")
# Hand-written code adds no raw guest access at a constant offset: each file
# keeps to its line in tools/tests/guest_offsets.baseline, which only falls (#395).
add_executable(guest_offsets_test tools/tests/guest_offsets.cpp)
add_test(NAME guest_offsets COMMAND guest_offsets_test "${CMAKE_SOURCE_DIR}")
add_test(NAME guest_offsets_self COMMAND guest_offsets_test --self-test)
# Only the backing directory (civ3/include/civ3/guest/) uses the guest machine:
# each other file keeps to its line in tools/tests/guest_boundary.baseline,
# which only falls (#454).
add_executable(guest_boundary_test tools/tests/guest_boundary.cpp)
add_test(NAME guest_boundary COMMAND guest_boundary_test "${CMAKE_SOURCE_DIR}")
add_test(NAME guest_boundary_self COMMAND guest_boundary_test --self-test)
# No JSON in the tooling, but the configuration files its tools dictate (#396).
add_executable(json_ban_test tools/tests/json_ban.cpp)
add_test(NAME json_ban COMMAND json_ban_test "${CMAKE_SOURCE_DIR}")
add_test(NAME json_ban_self COMMAND json_ban_test --self-test)
add_executable(gl_raster_test hle/test/gl_raster_test.cpp platform/src/gl_raster.cpp)
target_include_directories(gl_raster_test PRIVATE platform/src)
target_link_libraries(gl_raster_test PRIVATE Freetype::Freetype)
add_test(NAME gl_raster COMMAND gl_raster_test)
# guest.h's host-dependent paths, for this host and with ARM64's paths forced.
foreach(t guest_test guest_test_arm64_paths)
	add_executable(${t} runtime/test/guest_test.cpp runtime/src/cpu.cpp runtime/src/log.cpp)
	target_include_directories(${t} PRIVATE runtime/include)
	target_compile_options(${t} PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(${t} PRIVATE Threads::Threads)
	add_test(NAME ${t} COMMAND ${t})
endforeach()
target_compile_definitions(guest_test_arm64_paths PRIVATE GUEST_TEST_FORCED RC_HOST_FLIPS_NAN_SIGN=1
	RC_HOST_ALIGNED_ATOMICS_ONLY=1)
# The typed views of civ3/ and the game's layouts, and with ARM64's code
# paths of guest.h too.
foreach(t view_test view_test_arm64_paths)
	add_executable(${t} civ3/test/view_test.cpp runtime/src/cpu.cpp runtime/src/log.cpp)
	# civ3/test/ first, for its civ3_names.h: the views need no game addresses.
	target_include_directories(${t} PRIVATE civ3/test civ3/include runtime/include)
	target_compile_options(${t} PRIVATE ${CIV3_WARNINGS} -pedantic)
	target_link_libraries(${t} PRIVATE Threads::Threads)
	add_test(NAME ${t} COMMAND ${t})
endforeach()
target_compile_definitions(view_test_arm64_paths PRIVATE RC_HOST_FLIPS_NAN_SIGN=1
	RC_HOST_ALIGNED_ATOMICS_ONLY=1)
# Rule-logic unit tests (#460): run hand-written game logic headless on real
# saves against expectations recorded from the original binary.
if(CIV3_OVERRIDES)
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
		civ3/test/rules/guest_runner.cpp
		src/game_start.cpp
		${CIV3_RULE_TEST_SOURCES}
	)
	target_include_directories(rule_tests PRIVATE
		${CMAKE_SOURCE_DIR}
		src
		civ3/include
		jgl/include
		${RECOMP_OUT}/civ3
		${RECOMP_OUT}/jgl
	)
	target_link_libraries(rule_tests PRIVATE
		generated_shared generated_module handwritten handwritten_jgl
		hle platform rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype
	)
	if(CIV3_SHADOW)
		# The shadow check records its calls' values through the value hash's
		# ranges (ranges_call, ranges_hand_written).
		target_link_libraries(rule_tests PRIVATE shadow valuehash)
	endif()
	if(CIV3_COVERAGE)
		target_compile_definitions(rule_tests PRIVATE CIV3_COVERAGE)
	endif()
	target_compile_options(rule_tests PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS})
	# One test per group, so that ctest runs the groups side by side; each run
	# has its own temporary overlay. rule_tests_groups fails when the binary
	# registers a group this list lacks.
	set(CIV3_RULE_TEST_GROUPS ai ai_players ai_units city combat combat_pilot engine files jgl network remaining scenario trade
		ui_lists ui_misc ui_screens)
	foreach(group IN LISTS CIV3_RULE_TEST_GROUPS)
		add_test(NAME rule_tests_${group}
			COMMAND rule_tests --repo "${CMAKE_SOURCE_DIR}" --game-dir "${CIV3_DIR}" --group=${group})
		# Rules may enter a modal loop if a fixture accidentally invokes the UI.
		set_tests_properties(rule_tests_${group} PROPERTIES TIMEOUT 600)
	endforeach()
	add_test(NAME rule_tests_groups COMMAND ${CMAKE_COMMAND}
		"-DRULE_TESTS=$<TARGET_FILE:rule_tests>" "-DGROUPS=${CIV3_RULE_TEST_GROUPS}"
		-P "${CMAKE_SOURCE_DIR}/tools/tests/rule_groups_test.cmake")
	set_tests_properties(rule_tests_groups PROPERTIES TIMEOUT 30)
	add_test(NAME jgl_exit_status COMMAND ${CMAKE_COMMAND}
		"-DRULE_TESTS=$<TARGET_FILE:rule_tests>" "-DCIV3_DIR=${CIV3_DIR}"
		-P "${CMAKE_SOURCE_DIR}/tools/tests/jgl_exit_test.cmake")
	set_tests_properties(jgl_exit_status PROPERTIES TIMEOUT 30)

	# Reference recording build (deleted in step 5): compiles the same test
	# sources against generated_originals with no hand-written game code.
	if(NOT civ3_one_build)
		add_executable(rule_tests_reference EXCLUDE_FROM_ALL
			civ3/test/rules/guest_runner.cpp
			${CIV3_RULE_TEST_SOURCES}
		)
		target_include_directories(rule_tests_reference PRIVATE
			${CMAKE_SOURCE_DIR}
			civ3/include
			jgl/include
			${RECOMP_OUT}/civ3
			${RECOMP_OUT}/jgl
		)
		target_link_libraries(rule_tests_reference PRIVATE
			generated_shared generated_originals
			hle platform rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype
		)
		target_compile_definitions(rule_tests_reference PRIVATE CIV3_RULE_TEST_REFERENCE)
		# -g0 avoids Clang emitting .debug_addr relocations for unreferenced
		# hand-written function symbols used only as template tags.
		target_compile_options(rule_tests_reference PRIVATE ${CIV3_WARNINGS} ${CIV3_GAME_FLAGS} -g0)
	endif()
endif()
# The 16-bit sprite draw's row copy (jgl/include/jgl/keyed.h).
add_executable(jgl_keyed_test jgl/test/keyed_test.cpp)
target_include_directories(jgl_keyed_test PRIVATE jgl/include)
target_compile_options(jgl_keyed_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME jgl_keyed COMMAND jgl_keyed_test)
add_executable(vfs_test platform/test/vfs_test.cpp)
target_include_directories(vfs_test PRIVATE hle/test)
target_link_libraries(vfs_test PRIVATE platform)
if(WIN32)
	# Its file names are UTF-8.
	target_sources(vfs_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME vfs COMMAND vfs_test)
add_executable(platform_file_test platform/test/file_test.cpp)
target_include_directories(platform_file_test PRIVATE hle/test)
target_link_libraries(platform_file_test PRIVATE platform)
if(WIN32)
	target_sources(platform_file_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME platform_file COMMAND platform_file_test)
add_executable(platform_stream_test platform/test/stream_test.cpp)
target_include_directories(platform_stream_test PRIVATE hle/test)
target_link_libraries(platform_stream_test PRIVATE platform)
if(WIN32)
	target_sources(platform_stream_test PRIVATE src/win32/civ3remaster.manifest)
endif()
add_test(NAME platform_stream COMMAND platform_stream_test)
add_executable(ini_test platform/test/ini_test.cpp)
target_include_directories(ini_test PRIVATE hle/test)
target_link_libraries(ini_test PRIVATE platform)
add_test(NAME ini COMMAND ini_test)
add_executable(gesture_test platform/test/gesture_test.cpp)
# Linking every platform object without the HLE catches dependencies back
# into an import adapter, including ones hidden by static archive selection.
target_link_libraries(gesture_test PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,platform>")
target_compile_options(gesture_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME gesture COMMAND gesture_test)
# The network session (platform/net.h) and its backend's nodes, several in
# one process over 127.0.0.1, on the virtual clock.
add_executable(net_test platform/test/net_test.cpp)
target_include_directories(net_test PRIVATE platform/src)
target_link_libraries(net_test PRIVATE platform enet)
target_compile_options(net_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME net COMMAND net_test)
set_tests_properties(net PROPERTIES ENVIRONMENT "CIV3R_DETERMINISTIC=1")
add_executable(rounds_test platform/test/rounds_test.cpp)
target_include_directories(rounds_test PRIVATE platform/include)
target_compile_options(rounds_test PRIVATE ${CIV3_WARNINGS})
add_test(NAME rounds COMMAND rounds_test)
# Link all of the HLE: the kernel32 APIs need its kernel objects, threads and clock.
add_executable(sync_test hle/test/sync_test.cpp)
target_link_libraries(sync_test PRIVATE hle rcruntime)
add_test(NAME sync COMMAND sync_test)
set_tests_properties(sync PROPERTIES TIMEOUT 60)
add_executable(file_test hle/test/file_test.cpp)
target_link_libraries(file_test PRIVATE hle rcruntime)
add_test(NAME file COMMAND file_test)
add_executable(heap_test hle/test/heap_test.cpp)
target_link_libraries(heap_test PRIVATE hle rcruntime)
add_test(NAME heap COMMAND heap_test)
set_tests_properties(heap PROPERTIES ENVIRONMENT "CIV3R_RANGES=heap-test")
add_executable(lifetime_test hle/test/lifetime_test.cpp)
target_link_libraries(lifetime_test PRIVATE hle rcruntime)
add_test(NAME lifetime COMMAND lifetime_test)
# The agents' Stop hook against made-up runs and sessions (#388), the heavy
# lock's watchdog, disk floor and drain on a lock of their own (#389), and the
# git hooks, the gate's key and the agents' Bash hook on repositories of their
# own (#390).
if(NOT WIN32)
	add_test(NAME stop_hook COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/stop_hook_test.sh")
	add_test(NAME heavy COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/heavy_test.sh")
	add_test(NAME hooks COMMAND bash "${CMAKE_SOURCE_DIR}/tools/tests/hooks_test.sh")
endif()
# Other processes holding names are forked, and their lock files looked at.
if(NOT WIN32)
	add_executable(named_test hle/test/named_test.cpp)
	target_link_libraries(named_test PRIVATE hle rcruntime)
	add_test(NAME named COMMAND named_test)
endif()
