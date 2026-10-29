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
# tools/bundle-ios.sh makes the iPad app out of a plain executable.
if(IOS)
	set(CMAKE_MACOSX_BUNDLE OFF)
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
# checkout's game_steam/ link, or game_gog/ (tools/extract-gog.sh) without it.
if(EXISTS "${CMAKE_SOURCE_DIR}/game_steam" OR NOT EXISTS "${CMAKE_SOURCE_DIR}/game_gog")
	set(default_dir "${CMAKE_SOURCE_DIR}/game_steam")
else()
	set(default_dir "${CMAKE_SOURCE_DIR}/game_gog")
endif()
set(CIV3_DIR "${default_dir}" CACHE PATH "Civilization III Complete install directory")
set(CIV3_EXE "${CIV3_DIR}/Conquests/Civ3Conquests.exe")
set(CIV3_JGL "${CIV3_DIR}/Conquests/jgl.dll")
foreach(f ${CIV3_EXE} ${CIV3_JGL})
	if(NOT EXISTS "${f}")
		message(FATAL_ERROR "${f} not found; set CIV3_DIR to your Civ3 Complete install")
	endif()
endforeach()

# The release (Steam or GOG) is the one whose recompiler metadata was made
# from this Civ3Conquests.exe (tools/recomp/variants.py does the same).
file(MD5 "${CIV3_EXE}" exe_md5)
file(GLOB release_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/recomp/data/*")
set(CIV3_RELEASE "")
set(known_md5s "")
foreach(d ${release_dirs})
	if(EXISTS "${d}/Civ3Conquests.exe.json")
		file(READ "${d}/Civ3Conquests.exe.json" meta)
		string(JSON md5 GET "${meta}" md5)
		get_filename_component(release "${d}" NAME)
		string(APPEND known_md5s "\n  ${release}: ${md5}")
		if(md5 STREQUAL exe_md5)
			set(CIV3_RELEASE "${release}")
		endif()
	endif()
endforeach()
if(NOT CIV3_RELEASE)
	message(FATAL_ERROR "${CIV3_EXE} (MD5 ${exe_md5}) is not from a supported release of Civilization III "
		"Complete (Conquests 1.22). Supported Civ3Conquests.exe files:${known_md5s}")
endif()
message(STATUS "Civilization III Complete release: ${CIV3_RELEASE}")
set(CIV3_METADATA "${CMAKE_SOURCE_DIR}/tools/recomp/data/${CIV3_RELEASE}")

# What builds share, in the user's cache: FFmpeg (cmake/FFmpeg.cmake) and
# the recompiler's output (cmake/Recompile.cmake), each kept by what it is
# made from, so that other build directories and checkouts take it instead
# of making it again.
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

# ccache, where it is installed, with paths relative to the build directory:
# the objects of checkouts and build directories at the same inputs are the
# same (the generated code is too), so a new worktree's build takes them
# from ccache instead of compiling them. CCACHE_BASEDIR makes the paths in
# the compiler's arguments relative, and the prefix maps those in the
# objects' debug information.
option(CIV3_CCACHE "Compile through ccache where it is installed" ON)
find_program(CCACHE ccache)
if(CIV3_CCACHE AND CCACHE AND NOT CMAKE_HOST_WIN32)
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
# CIV3R_SHADOW names runs both from the same state and compares what they
# leave (civ3/state/shadow.cpp). Slow where it shadows; for finding where a
# hand-written function differs in the golden master's sessions.
option(CIV3_SHADOW "Run the originals of chosen hand-written functions beside them and compare" OFF)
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
if(CIV3_OVERRIDES)
	recompile_module(civ3 "${CIV3_EXE}" "${CIV3_METADATA}/Civ3Conquests.exe.json"
		OVERRIDES "${CMAKE_SOURCE_DIR}/civ3/overrides.toml")
else()
	recompile_module(civ3 "${CIV3_EXE}" "${CIV3_METADATA}/Civ3Conquests.exe.json"
		NAMES "${CMAKE_SOURCE_DIR}/civ3/overrides.toml")
endif()
recompile_module(jgl "${CIV3_JGL}" "${CIV3_METADATA}/jgl.dll.json")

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
add_library(recompiled OBJECT ${CIV3_GENERATED_SOURCES} ${JGL_GENERATED_SOURCES})
target_include_directories(recompiled PRIVATE runtime/include ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
target_compile_options(recompiled PRIVATE -w -O2 -fno-strict-aliasing)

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
target_compile_options(rcruntime PRIVATE ${CIV3_WARNINGS})

# The platform under the HLE and the hand-written code: the file system on
# the host's files and the INI files on it (platform/include/platform/).
add_library(platform STATIC platform/src/cp1252.cpp platform/src/dialog.cpp platform/src/file.cpp platform/src/ini.cpp platform/src/vfs.cpp)
target_include_directories(platform PUBLIC platform/include)
target_link_libraries(platform PUBLIC rcruntime SDL3::SDL3)
target_compile_options(platform PRIVATE ${CIV3_WARNINGS})

file(GLOB HLE_SOURCES CONFIGURE_DEPENDS hle/src/*.cpp)
if(NOT CIV3_DEBUG_OVERLAY)
	list(REMOVE_ITEM HLE_SOURCES ${CMAKE_SOURCE_DIR}/hle/src/overlay.cpp)
endif()
# An OBJECT library so the self-registering API implementations are never
# dropped by the linker.
add_library(hle OBJECT ${HLE_SOURCES})
target_include_directories(hle PUBLIC hle/include)
target_link_libraries(hle PUBLIC platform rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype Threads::Threads)
target_compile_options(hle PRIVATE ${CIV3_WARNINGS} -Wno-unused-parameter)
if(CIV3_DEBUG_OVERLAY)
	target_link_libraries(hle PUBLIC imgui)
	target_compile_definitions(hle PUBLIC CIV3R_DEBUG_OVERLAY)
endif()
include(cmake/Shaders.cmake)

add_executable(Civ3Remaster src/main.cpp)
if(WIN32)
	# The application manifest: UTF-8 narrow strings (src/win32/civ3remaster.manifest).
	target_sources(Civ3Remaster PRIVATE src/win32/civ3remaster.manifest)
endif()
target_link_libraries(Civ3Remaster PRIVATE recompiled hle rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype)
target_include_directories(Civ3Remaster PRIVATE ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
target_compile_options(Civ3Remaster PRIVATE ${CIV3_WARNINGS})
target_compile_definitions(Civ3Remaster PRIVATE CIV3R_RELEASE="${CIV3_RELEASE}")
# Hand-written game code. It builds against rc/guest.h only, as it also runs
# in the recompiler's tester (civ3/include/civ3/override.h), and the
# release's named globals and imports, which the recompiler writes to
# civ3_names.h.
string(TOUPPER "${CIV3_RELEASE}" release_upper)
if(CIV3_OVERRIDES)
	# The files are the recompiler's list, which the tester builds too; the
	# glob only makes adding or removing one configure again.
	file(GLOB_RECURSE civ3_files CONFIGURE_DEPENDS civ3/*.cpp)
	execute_process(COMMAND "${RECOMP_PYTHON}" -m recomp handwritten-sources "${CMAKE_SOURCE_DIR}"
		WORKING_DIRECTORY "${RECOMP_DIR}" OUTPUT_VARIABLE CIV3_SOURCES OUTPUT_STRIP_TRAILING_WHITESPACE
		RESULT_VARIABLE rv)
	if(NOT rv EQUAL 0)
		message(FATAL_ERROR "listing the hand-written sources failed")
	endif()
	string(REPLACE "\n" ";" CIV3_SOURCES "${CIV3_SOURCES}")
	add_library(handwritten OBJECT ${CIV3_SOURCES})
	target_include_directories(handwritten PRIVATE runtime/include civ3/include platform/include ${RECOMP_OUT}/civ3)
	# The structures' layouts are the release's (civ3/include/civ3/view.h).
	target_compile_definitions(handwritten PRIVATE CIV3_RELEASE_${release_upper})
	target_compile_options(handwritten PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(Civ3Remaster PRIVATE handwritten platform)
endif()
# The golden master's state hash by value (civ3/state/value_hash.cpp), a
# testing aid that builds without overrides too: it walks the typed views,
# with the release's globals.
# The debug overlay's view of the game (civ3/state/debug_probe.cpp) builds
# with it, for the same reasons.
add_library(valuehash OBJECT civ3/state/value_hash.cpp civ3/state/debug_probe.cpp)
target_include_directories(valuehash PRIVATE civ3/include hle/include ${RECOMP_OUT}/civ3)
if(CIV3_DEBUG_OVERLAY)
	target_compile_definitions(valuehash PRIVATE CIV3R_DEBUG_OVERLAY)
endif()
target_link_libraries(valuehash PRIVATE rcruntime)
target_compile_definitions(valuehash PRIVATE CIV3_RELEASE_${release_upper})
target_compile_options(valuehash PRIVATE ${CIV3_WARNINGS})
target_link_libraries(Civ3Remaster PRIVATE valuehash)
# The game's code and everything that touches guest memory under it, and so
# the tests that link the runtime.
if(CIV3_STACK_AUDIT)
	target_compile_definitions(rcruntime PUBLIC RC_STACK_AUDIT)
	target_compile_definitions(recompiled PRIVATE RC_STACK_AUDIT)
	if(CIV3_OVERRIDES)
		target_compile_definitions(handwritten PRIVATE RC_STACK_AUDIT)
	endif()
endif()
if(CIV3_COVERAGE AND CIV3_OVERRIDES)
	target_compile_definitions(handwritten PRIVATE CIV3_COVERAGE)
endif()
if(CIV3_SHADOW AND CIV3_OVERRIDES)
	target_compile_definitions(handwritten PRIVATE CIV3_SHADOW)
	add_library(shadow OBJECT civ3/state/shadow.cpp)
	target_include_directories(shadow PRIVATE civ3/include hle/include ${RECOMP_OUT}/civ3)
	target_link_libraries(shadow PRIVATE rcruntime)
	target_compile_options(shadow PRIVATE ${CIV3_WARNINGS})
	target_link_libraries(Civ3Remaster PRIVATE shadow)
endif()
# Exported symbols give trap backtraces the generated function names.
set_target_properties(Civ3Remaster PROPERTIES ENABLE_EXPORTS ON)

# Drop-in install: `cmake --install build --strip --prefix "<install>/Conquests"`
# puts the executable next to Civ3Conquests.exe.
install(TARGETS Civ3Remaster RUNTIME DESTINATION .)
# iPadOS: `ninja app` makes Civ3Remaster.app, which carries CIV3_DIR's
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
add_executable(gl_raster_test hle/test/gl_raster_test.cpp hle/src/gl_raster.cpp)
target_include_directories(gl_raster_test PRIVATE hle/src)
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
# The typed views of civ3/ and the game's layouts, for both releases whatever
# this build's, and with ARM64's code paths of guest.h too.
foreach(release steam gog)
	string(TOUPPER "${release}" release_upper)
	foreach(t view_test_${release} view_test_${release}_arm64_paths)
		add_executable(${t} civ3/test/view_test.cpp runtime/src/cpu.cpp runtime/src/log.cpp)
		# civ3/test/ first, for its civ3_names.h: the views need no game addresses.
		target_include_directories(${t} PRIVATE civ3/test civ3/include runtime/include)
		target_compile_options(${t} PRIVATE ${CIV3_WARNINGS} -pedantic)
		target_compile_definitions(${t} PRIVATE CIV3_RELEASE_${release_upper})
		target_link_libraries(${t} PRIVATE Threads::Threads)
		add_test(NAME ${t} COMMAND ${t})
	endforeach()
	target_compile_definitions(view_test_${release}_arm64_paths PRIVATE RC_HOST_FLIPS_NAN_SIGN=1
		RC_HOST_ALIGNED_ATOMICS_ONLY=1)
endforeach()
# Hand-written code names the release only in the typed views' layouts
# (#259): the lint, with its reviewed exceptions.
add_test(NAME release_branches COMMAND "${RECOMP_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/tests/releases.py"
	"${CMAKE_SOURCE_DIR}")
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
add_executable(ini_test platform/test/ini_test.cpp)
target_include_directories(ini_test PRIVATE hle/test)
target_link_libraries(ini_test PRIVATE platform)
add_test(NAME ini COMMAND ini_test)
# Link all of the HLE: the kernel32 APIs need its kernel objects, threads and clock.
add_executable(sync_test hle/test/sync_test.cpp)
target_link_libraries(sync_test PRIVATE hle rcruntime)
add_test(NAME sync COMMAND sync_test)
set_tests_properties(sync PROPERTIES TIMEOUT 60)
add_executable(file_test hle/test/file_test.cpp)
target_link_libraries(file_test PRIVATE hle rcruntime)
add_test(NAME file COMMAND file_test)
# Other processes holding names are forked, and their lock files looked at.
if(NOT WIN32)
	add_executable(named_test hle/test/named_test.cpp)
	target_link_libraries(named_test PRIVATE hle rcruntime)
	add_test(NAME named COMMAND named_test)
endif()
