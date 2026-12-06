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
# The game is Rust, which cargo builds as one static library (platform/main);
# the C compiler builds what C remains (the build's stamps, the shared pool's
# slots, FFmpeg and SDL3) and links the executable.
project(civ3remaster LANGUAGES C)
# tools/bundle-ios.sh makes the iOS app out of a plain executable.
if(IOS)
	set(CMAKE_MACOSX_BUNDLE OFF)
endif()

# The bash that runs the build's scripts. On Windows, Git's comes before the
# PATH's, where System32's is WSL's, which cannot open the checkout's paths.
find_program(CIV3_HOST_BASH bash HINTS "$ENV{ProgramFiles}/Git/bin")
mark_as_advanced(CIV3_HOST_BASH)

# Install the repository's git hooks (tools/hooks/install.sh) in a git checkout
# when bash is available.
if(EXISTS "${CMAKE_SOURCE_DIR}/.git")
	if(CIV3_HOST_BASH)
		execute_process(COMMAND "${CIV3_HOST_BASH}" "${CMAKE_SOURCE_DIR}/tools/hooks/install.sh" RESULT_VARIABLE hooks_result)
		if(NOT hooks_result EQUAL 0)
			message(WARNING "tools/hooks/install.sh failed (${hooks_result}): the repository's git hooks may be off")
		endif()
	endif()
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Installation data for gameplay, rule tests, and packaging.
# Building Civ3Remaster itself needs no game files.
set(CIV3_DIR "${CMAKE_SOURCE_DIR}/game_gog" CACHE PATH "Civilization III Complete install directory")

# The build's identity and version: the source tree's inputs key, which
# network peers compare (independent of the build directory and host), and
# its commit hash. A step of every build writes each into a header of
# generated/ only when it changed, and only the stamp library
# (platform/stamp) includes them.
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
	COMMAND "${CMAKE_COMMAND}" "-DBASH=${CIV3_HOST_BASH}" "-DSOURCE=${CMAKE_SOURCE_DIR}"
		"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/stamp/net_identity.h.in" "-DOUT=${CIV3_IDENTITY_HEADER}"
		-P "${CMAKE_SOURCE_DIR}/cmake/BuildIdentity.cmake"
	BYPRODUCTS "${CIV3_IDENTITY_HEADER}"
	COMMENT "The build's identity"
	VERBATIM)
set(CIV3_VERSION_HEADER "${CMAKE_BINARY_DIR}/generated/build_version.h")
add_custom_target(build_version
	COMMAND "${CMAKE_COMMAND}" "-DGIT=${CIV3_IDENTITY_GIT}" "-DSOURCE=${CMAKE_SOURCE_DIR}"
		"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/stamp/build_version.h.in" "-DOUT=${CIV3_VERSION_HEADER}"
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

option(CIV3_RELEASE "Optimise for the game's speed at the cost of build time (cargo's release-lto profile: one codegen unit and fat LTO)" OFF)

# The C objects of checkouts and build directories at the same inputs are the
# same: the prefix maps make the paths in them relative, so that the gate's
# reuse of results keys an executable linked in another checkout alike
# (cargo's builds remap theirs the same way, below). The last map that
# matches wins: the build directory may be in the source tree.
file(RELATIVE_PATH source_from_build "${CMAKE_BINARY_DIR}" "${CMAKE_SOURCE_DIR}")
if(source_from_build STREQUAL "")
	set(source_from_build .)
endif()
if(NOT MSVC)
	add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=${source_from_build}"
		"-ffile-prefix-map=${CMAKE_BINARY_DIR}=.")
endif()
# ccache, where it is installed, for the C that the build compiles: with the
# prefix maps above and CCACHE_BASEDIR, which makes the paths in the
# compiler's arguments relative, a new worktree's build takes the objects of
# another checkout's from it.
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
	# share and fill.
	set(CIV3_CCACHE_DIR "${CIV3_CACHE_ROOT}/ccache" CACHE PATH "ccache's directory for development builds")
	set(CIV3_CCACHE_SIZE "10G" CACHE STRING "Largest size of CIV3_CCACHE_DIR (ccache's max_size)")
	set(CMAKE_C_COMPILER_LAUNCHER "${CMAKE_COMMAND}" -E env "CCACHE_BASEDIR=${ccache_base}"
		"CCACHE_DIR=${CIV3_CCACHE_DIR}" "CCACHE_MAXSIZE=${CIV3_CCACHE_SIZE}" "CCACHE_SLOPPINESS=time_macros")
	if(CIV3_SLOT AND NOT CIV3_SLOT MATCHES "[ \t]")
		list(APPEND CMAKE_C_COMPILER_LAUNCHER "CCACHE_PREFIX=${CIV3_SLOT}" "${CCACHE}")
	else()
		# ccache splits its prefix string on spaces.
		list(APPEND CMAKE_C_COMPILER_LAUNCHER ${CIV3_SLOT} "${CCACHE}")
	endif()
endif()

include(cmake/Dependencies.cmake)

# Coverage records which of the game's functions the golden master's
# sessions run: the Rust code instrumented by rustc (-Cinstrument-coverage),
# its counters written at the process's end (civ3-core's process).
option(CIV3_COVERAGE "Count the game's code that runs (-Cinstrument-coverage)" OFF)
# Warnings fail the build of the hand-written code, C and Rust alike: a
# warning there has hidden a bug that only one host's build compiles.
option(CIV3_WERROR "Fail the build on warnings in hand-written code" ON)
set(CIV3_WARNINGS -Wall -Wextra)
if(CIV3_WERROR)
	list(APPEND CIV3_WARNINGS -Werror)
endif()

# Only x86-64 and ARM64 hosts are supported; other architectures have not been
# verified for NaN bit patterns and unaligned atomics.
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|aarch64|arm64|ARM64)$")
	message(FATAL_ERROR "Only x86-64 and ARM64 hosts are supported (this is ${CMAKE_SYSTEM_PROCESSOR}).")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$" AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
	message(WARNING "ARM64 Linux builds have run under qemu-user only; on hardware only macOS has (docs/ARCHITECTURE.md, \"Host CPU\").")
endif()

include(cmake/Shaders.cmake)

# Cargo: its target, toolchain, profile and flags, which the game's build and
# the tests' (below) share.
find_program(CIV3_CARGO cargo REQUIRED)
set(rust_target_dir "${CMAKE_BINARY_DIR}/cargo")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
	set(rust_arch aarch64)
else()
	set(rust_arch x86_64)
endif()
if(IOS)
	set(rust_target "${rust_arch}-apple-ios")
	if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator" AND rust_arch STREQUAL "aarch64")
		string(APPEND rust_target "-sim")
	endif()
elseif(APPLE)
	set(rust_target "${rust_arch}-apple-darwin")
elseif(WIN32)
	set(rust_target "${rust_arch}-pc-windows-msvc")
else()
	set(rust_target "${rust_arch}-unknown-linux-gnu")
endif()
string(REPLACE "-" "_" rust_env_target "${rust_target}")
string(TOUPPER "${rust_env_target}" rust_env_upper)
set(rust_env "CIV3_PRESENT_VERT=${present_vert}" "CIV3_PRESENT_FRAG=${present_frag}")
# The SDL3 that the game links, which the crates' build scripts give their
# test programs, also where CMake built it for want of the host's. The
# game's build has it too, so that it and the tests' leave each other's
# crates as they are.
foreach(sdl3 SDL3::SDL3-shared SDL3::SDL3-static)
	if(TARGET ${sdl3})
		list(APPEND rust_env "CIV3_SDL3=$<TARGET_LINKER_FILE:${sdl3}>")
		# Windows's SDL3 is vcpkg's static library, which calls system
		# libraries that only its target names: the tests' programs, which
		# cargo links, name them too.
		if(WIN32 AND sdl3 STREQUAL "SDL3::SDL3-static")
			get_target_property(sdl3_interface ${sdl3} INTERFACE_LINK_LIBRARIES)
			set(sdl3_system)
			foreach(item IN LISTS sdl3_interface)
				string(REGEX REPLACE "^\\$<LINK_ONLY:(.+)>$" "\\1" item "${item}")
				if(NOT TARGET "${item}" AND NOT item MATCHES "[$<>:]")
					list(APPEND sdl3_system "${item}")
				endif()
			endforeach()
			string(JOIN " " sdl3_system ${sdl3_system})
			list(APPEND rust_env "CIV3_SDL3_SYSTEM_LIBS=${sdl3_system}")
		endif()
		break()
	endif()
endforeach()
# FFmpeg's headers, which bindgen reads; CMake links its archives.
set(rust_ffmpeg_env "FFMPEG_DIR=${ffmpeg_prefix}")
if(IOS)
	set(rust_bindgen_sdk "${ffmpeg_sysroot}")
elseif(APPLE AND CMAKE_OSX_SYSROOT)
	set(rust_bindgen_sdk "${CMAKE_OSX_SYSROOT}")
	if(NOT IS_ABSOLUTE "${rust_bindgen_sdk}")
		execute_process(COMMAND xcrun --sdk "${rust_bindgen_sdk}" --show-sdk-path
			OUTPUT_VARIABLE rust_bindgen_sdk OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
	endif()
endif()
if(rust_bindgen_sdk)
	list(APPEND rust_ffmpeg_env "BINDGEN_EXTRA_CLANG_ARGS_${rust_env_target}=-isysroot \"${rust_bindgen_sdk}\"")
elseif(WIN32 AND rust_arch STREQUAL "x86_64")
	# Windows headers can pull in Clang's AMX intrinsics. Bindgen emits a
	# tile type that is both packed and aligned, which Rust rejects.
	string(JOIN " " rust_bindgen_args
		-D__AMXINTRIN_H -D__AMX_FP16INTRIN_H -D__AMX_COMPLEXINTRIN_H
		-D__AMXFP8INTRIN_H -D__AMXMOVRSINTRIN_H -D__AMX_AVX512INTRIN_H)
	list(APPEND rust_ffmpeg_env "BINDGEN_EXTRA_CLANG_ARGS_${rust_env_target}=${rust_bindgen_args}")
endif()
list(APPEND rust_env ${rust_ffmpeg_env})
if(CMAKE_OSX_DEPLOYMENT_TARGET)
	if(IOS)
		list(APPEND rust_env "IPHONEOS_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
	else()
		list(APPEND rust_env "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
	endif()
endif()
# The paths in what rustc writes (debug information, panics' locations) made
# relative as the C's are, so that archives built from the same inputs in
# different checkouts are the same. Cargo leaves the flags out of its
# artifacts' names and hashes when they remap paths, so they do not change
# those either. The last map that matches wins.
set(rust_flags "--remap-path-prefix=${CMAKE_SOURCE_DIR}=${source_from_build}"
	"--remap-path-prefix=${CMAKE_BINARY_DIR}=.")
if(CIV3_WERROR)
	list(APPEND rust_flags -Dwarnings)
endif()
if(CIV3_COVERAGE)
	list(APPEND rust_flags -Cinstrument-coverage --cfg civ3_coverage "--check-cfg=cfg(civ3_coverage)")
endif()
string(JOIN " " rust_flags ${rust_flags})
# Debug builds take cargo's dev profile; CIV3_RELEASE its release-lto
# (Cargo.toml); the others its release.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	set(rust_profile dev)
	set(rust_profile_dir debug)
elseif(CIV3_RELEASE)
	set(rust_profile release-lto)
	set(rust_profile_dir release-lto)
else()
	set(rust_profile release)
	set(rust_profile_dir release)
endif()
set(rust_features)
if(CIV3_DEBUG_OVERLAY)
	set(rust_features --features debug-overlay)
	list(APPEND rust_env "CIV3_OVERLAY_VERT=${overlay_vert}" "CIV3_OVERLAY_FRAG=${overlay_frag}")
endif()

# The build's stamps: the commit hash and the inputs key, in a library of
# their own that the game reads as it starts. A commit that changes nothing
# else rebuilds this library alone, and golden gate's reuse of results keys an
# executable by its other link inputs (libbuild_stamp.a is left out).
add_library(build_stamp STATIC platform/stamp/build_stamp.c)
target_include_directories(build_stamp PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(build_stamp build_identity build_version)
target_compile_options(build_stamp PRIVATE ${CIV3_WARNINGS})

# The game: cargo builds civ3-main (platform/main, which holds the process's
# main and runs the launcher, crates/app) as one static library, and the C
# compiler links it with the stamp library, SDL3, FFmpeg and the host's
# libraries into Civ3Remaster.
set(rust_game_lib "${rust_target_dir}/${rust_target}/${rust_profile_dir}/${CMAKE_STATIC_LIBRARY_PREFIX}civ3_main${CMAKE_STATIC_LIBRARY_SUFFIX}")
file(GLOB_RECURSE rust_game_sources CONFIGURE_DEPENDS
	"${CMAKE_SOURCE_DIR}/platform/*.rs" "${CMAKE_SOURCE_DIR}/platform/*/Cargo.toml"
	"${CMAKE_SOURCE_DIR}/crates/*.rs" "${CMAKE_SOURCE_DIR}/crates/*/Cargo.toml")
set(rust_game_shaders ${present_spirv} shaders/present.metal)
if(CIV3_DEBUG_OVERLAY)
	list(APPEND rust_game_shaders ${overlay_spirv} shaders/overlay.metal)
endif()
add_custom_command(OUTPUT "${rust_game_lib}"
	COMMAND "${CMAKE_COMMAND}" -E env ${rust_env} "CARGO_TARGET_DIR=${rust_target_dir}"
		"CARGO_TARGET_${rust_env_upper}_RUSTFLAGS=${rust_flags}"
		"${CIV3_CARGO}" build --manifest-path "${CMAKE_SOURCE_DIR}/Cargo.toml" -p civ3-main
		--locked --target "${rust_target}" --profile ${rust_profile} ${rust_features}
	DEPENDS ${rust_game_sources} Cargo.toml Cargo.lock .cargo/config.toml ${rust_game_shaders}
	VERBATIM)
add_custom_target(build_rust_game DEPENDS "${rust_game_lib}")
add_dependencies(build_rust_game ffmpeg)
add_library(rust_game STATIC IMPORTED)
set_target_properties(rust_game PROPERTIES IMPORTED_LOCATION "${rust_game_lib}")
add_dependencies(rust_game build_rust_game)
# The archive calls each of these, so they come after it in the link.
target_link_libraries(rust_game INTERFACE build_stamp ffmpeg SDL3::SDL3)
if(WIN32)
	target_link_libraries(rust_game INTERFACE ws2_32 iphlpapi userenv dbghelp ntdll)
elseif(IOS)
	# The long press's haptic tap (UIKit's feedback generator).
	target_link_libraries(rust_game INTERFACE "-framework Security" "-framework SystemConfiguration"
		"-framework UIKit")
elseif(APPLE)
	target_link_libraries(rust_game INTERFACE "-framework Security" "-framework SystemConfiguration")
else()
	target_link_libraries(rust_game INTERFACE ${CMAKE_DL_LIBS} m Threads::Threads)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	# A prefix replay's root takes a slot of the shared pool for each suffix
	# it plays beside the others (civ3-autotest).
	add_library(civ3_slots STATIC tools/slot/civ3_slot.c)
	target_compile_definitions(civ3_slots PRIVATE CIV3_SLOT_LIBRARY)
	target_compile_options(civ3_slots PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(rust_game INTERFACE civ3_slots)
endif()
if(CIV3_COVERAGE)
	# The profiler runtime that the instrumented archive calls, which rustc
	# links into an executable of its own and leaves out of a static library.
	find_program(CIV3_RUSTC rustc REQUIRED)
	mark_as_advanced(CIV3_RUSTC)
	execute_process(COMMAND "${CIV3_RUSTC}" --print sysroot
		OUTPUT_VARIABLE rust_sysroot OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
	file(GLOB rust_profiler "${rust_sysroot}/lib/rustlib/${rust_target}/lib/libprofiler_builtins-*.rlib")
	if(NOT rust_profiler)
		message(FATAL_ERROR "CIV3_COVERAGE: no profiler runtime in ${rust_sysroot} for ${rust_target}")
	endif()
	target_link_libraries(rust_game INTERFACE ${rust_profiler})
	# Its initializer, which takes LLVM_PROFILE_FILE, as rustc and clang
	# have the linker keep it.
	if(APPLE)
		target_link_options(rust_game INTERFACE "LINKER:-u,___llvm_profile_runtime")
	elseif(WIN32)
		target_link_options(rust_game INTERFACE "LINKER:/INCLUDE:__llvm_profile_runtime")
	else()
		target_link_options(rust_game INTERFACE "LINKER:-u,__llvm_profile_runtime")
	endif()
endif()

# CMake makes an executable only of a source: the game's is a comment, as its
# main is the archive's.
set(game_source "${CMAKE_BINARY_DIR}/generated/game.c")
file(CONFIGURE OUTPUT "${game_source}" CONTENT "/* The game's main is civ3-main's (platform/main). */\n")
add_executable(Civ3Remaster "${game_source}")
if(WIN32)
	# The application manifest: UTF-8 narrow strings.
	target_sources(Civ3Remaster PRIVATE platform/main/win32/civ3remaster.manifest)
	# The game runs on the main thread, whose stack Windows makes 1 MiB, which
	# a debug build's frames overflow on start: 8 MiB, as Linux and macOS give.
	target_link_options(Civ3Remaster PRIVATE "LINKER:/STACK:8388608")
endif()
# Exported symbols give backtraces readable function names.
set_target_properties(Civ3Remaster PROPERTIES LINKER_LANGUAGE C ENABLE_EXPORTS ON)
target_link_libraries(Civ3Remaster PRIVATE rust_game)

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

# Tests (`ctest --test-dir build`), which run on the build's host: not for
# iOS, whose executables run only inside an app.
if(IOS)
	return()
endif()
enable_testing()
if(CIV3_SLOT)
	set(slot_test_command "${CIV3_SLOT}" --test)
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

# Each workspace member's tests (cargo test -p <member>), with the build's
# toolchain, target, profile and instrumentation, the rule tests among them,
# which play the install at CIV3_DIR: cargo_build builds all of them first, so
# that the members' tests then run side by side. The members are the root
# manifest's, so that one added later has its test too.
if(NOT CMAKE_CROSSCOMPILING)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/Cargo.toml")
	file(READ "${CMAKE_SOURCE_DIR}/Cargo.toml" workspace)
	if(NOT workspace MATCHES "\nmembers = \\[([^]]*)\\]")
		message(FATAL_ERROR "Cargo.toml: no members = [...] in its [workspace]")
	endif()
	string(REGEX MATCHALL "\"[^\"]+\"" members "${CMAKE_MATCH_1}")
	set(rust_packages)
	foreach(member IN LISTS members)
		string(REPLACE "\"" "" member "${member}")
		set(manifest "${CMAKE_SOURCE_DIR}/${member}/Cargo.toml")
		set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
		file(READ "${manifest}" package)
		if(NOT package MATCHES "\\[package\\]\nname = \"([^\"]+)\"")
			message(FATAL_ERROR "${manifest}: no name at the start of its [package]")
		endif()
		list(APPEND rust_packages "${CMAKE_MATCH_1}")
	endforeach()
	# The tests' programs share the game's target directory and flags, so
	# that neither build makes the other's crates again.
	set(rust_test_command "${CMAKE_COMMAND}" -E env ${rust_env} "CIV3_DIR=${CIV3_DIR}"
		"CARGO_TARGET_DIR=${rust_target_dir}" "CARGO_TARGET_${rust_env_upper}_RUSTFLAGS=${rust_flags}"
		"${CIV3_CARGO}" test --manifest-path "${CMAKE_SOURCE_DIR}/Cargo.toml" --locked --target "${rust_target}"
		--profile ${rust_profile})
	add_test(NAME cargo_build COMMAND "${CMAKE_COMMAND}" "-DPACKAGES=${rust_packages}"
		"-DCOMMAND=${rust_test_command}" -P "${CMAKE_SOURCE_DIR}/cmake/CargoTestBuild.cmake")
	set_tests_properties(cargo_build PROPERTIES FIXTURES_SETUP cargo_tests TIMEOUT 3600 RUN_SERIAL ON)
	# The members whose tests play the game in child processes on every CPU
	# (the rule tests and the saves' loads) take the whole shared pool.
	set(rust_heavy_packages civ3-app civ3-game civ3-ui)
	foreach(package IN LISTS rust_packages)
		if(package IN_LIST rust_heavy_packages AND CIV3_SLOT)
			set(slot "${CIV3_SLOT}" --slots=all --test)
		else()
			set(slot ${slot_test_command})
		endif()
		add_test(NAME cargo_${package} COMMAND ${slot} ${rust_test_command} -p ${package})
		set_tests_properties(cargo_${package} PROPERTIES FIXTURES_REQUIRED cargo_tests)
		heavy_test_timeout(cargo_${package} 1800)
	endforeach()
endif()

# The game runs on the install to its first screen and leaves it on its
# scripted session's quit (SDL's video, the settings, the scripted session,
# the VFS and FFmpeg linked and running, the game's objects made and
# WinMain started), and the launcher refuses an argument it does not know
# and a folder without the game.
foreach(case start usage install)
	add_test(NAME rust_game_${case} COMMAND "${CMAKE_COMMAND}" "-DGAME=$<TARGET_FILE:Civ3Remaster>"
		"-DCIV3_DIR=${CIV3_DIR}" "-DSCRATCH=${CMAKE_BINARY_DIR}/rust_game_test" "-DCASE=${case}"
		-P "${CMAKE_SOURCE_DIR}/cmake/RustGameTest.cmake")
	set_tests_properties(rust_game_${case} PROPERTIES TIMEOUT 60)
endforeach()
# The window tests, one test per case_<name> function of their scripts, so
# that their cases run side by side: window_close (closing the window on each
# screen), window_resize (screens after a change of resolution against runs
# started at that size) and remaster_settings (the Remaster Settings popup).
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

add_test(NAME build_version COMMAND ${CMAKE_COMMAND}
	"-DGIT=${CIV3_IDENTITY_GIT}" "-DSCRIPT=${CMAKE_SOURCE_DIR}/cmake/BuildVersion.cmake"
	"-DTEMPLATE=${CMAKE_SOURCE_DIR}/platform/stamp/build_version.h.in"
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
