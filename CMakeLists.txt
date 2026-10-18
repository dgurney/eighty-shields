cmake_minimum_required(VERSION 3.28)
project(civ3remaster LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# The game's own files are the input to the recompiler. Point this at a Civ3
# Complete install (the directory that contains Conquests/).
set(CIV3_DIR "${CMAKE_SOURCE_DIR}/game" CACHE PATH "Civilization III Complete install directory")
set(CIV3_EXE "${CIV3_DIR}/Conquests/Civ3Conquests.exe")
set(CIV3_JGL "${CIV3_DIR}/Conquests/jgl.dll")
foreach(f ${CIV3_EXE} ${CIV3_JGL})
	if(NOT EXISTS "${f}")
		message(FATAL_ERROR "${f} not found; set CIV3_DIR to your Civ3 Complete install")
	endif()
endforeach()

include(cmake/Dependencies.cmake)
include(cmake/Recompile.cmake)

recompile_module(civ3 "${CIV3_EXE}" "${CMAKE_SOURCE_DIR}/tools/recomp/data/Civ3Conquests.exe.json")
recompile_module(jgl "${CIV3_JGL}" "${CMAKE_SOURCE_DIR}/tools/recomp/data/jgl.dll.json")

# Never fuse multiplies and adds: GCC does it by default in GNU modes and Clang
# in all modes, and it would change the game's x87 arithmetic and the
# rasterised map lines.
add_compile_options(-ffp-contract=off)

# rc/guest.h handles how ARM64 differs from x86-64 (NaN bit patterns,
# unaligned atomics); other hosts are unknown (docs/ARCHITECTURE.md, "Host CPU").
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|aarch64|arm64|ARM64)$")
	message(FATAL_ERROR "Only x86-64 and ARM64 hosts are supported (this is ${CMAKE_SYSTEM_PROCESSOR}).")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
	message(WARNING "ARM64 builds have run under qemu-user only, not on ARM64 hardware (docs/ARCHITECTURE.md, \"Host CPU\").")
endif()

# Generated code: always optimised, since even debug builds need playable
# speed. Its warnings are about patterns in the original machine code (unused
# labels and values), so they are silenced.
add_library(recompiled OBJECT ${CIV3_GENERATED_SOURCES} ${JGL_GENERATED_SOURCES})
target_include_directories(recompiled PRIVATE runtime/include ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
target_compile_options(recompiled PRIVATE -w -O2 -fno-strict-aliasing)

add_library(rcruntime STATIC
	runtime/src/cpu.cpp
	runtime/src/dispatch.cpp
	runtime/src/loader.cpp
	runtime/src/log.cpp
	runtime/src/memory.cpp
	runtime/src/thread.cpp
)
target_include_directories(rcruntime PUBLIC runtime/include)
target_compile_options(rcruntime PRIVATE -Wall -Wextra)

file(GLOB HLE_SOURCES CONFIGURE_DEPENDS hle/src/*.cpp)
# An OBJECT library so the self-registering API implementations are never
# dropped by the linker.
add_library(hle OBJECT ${HLE_SOURCES})
target_include_directories(hle PUBLIC hle/include)
target_link_libraries(hle PUBLIC rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype Threads::Threads)
target_compile_options(hle PRIVATE -Wall -Wextra -Wno-unused-parameter)
include(cmake/Shaders.cmake)

add_executable(Civ3Remaster src/main.cpp)
target_link_libraries(Civ3Remaster PRIVATE recompiled hle rcruntime tlsf miniaudio ffmpeg SDL3::SDL3 Freetype::Freetype)
target_include_directories(Civ3Remaster PRIVATE ${RECOMP_OUT}/civ3 ${RECOMP_OUT}/jgl)
target_compile_options(Civ3Remaster PRIVATE -Wall -Wextra)
# Exported symbols give trap backtraces the generated function names.
set_target_properties(Civ3Remaster PROPERTIES ENABLE_EXPORTS ON)

# Drop-in install: `cmake --install build --strip --prefix "<install>/Conquests"`
# puts the executable next to Civ3Conquests.exe.
install(TARGETS Civ3Remaster RUNTIME DESTINATION .)

# Unit tests (`ctest --test-dir build`).
enable_testing()
add_executable(gl_raster_test hle/test/gl_raster_test.cpp hle/src/gl_raster.cpp)
target_include_directories(gl_raster_test PRIVATE hle/src)
target_link_libraries(gl_raster_test PRIVATE Freetype::Freetype)
add_test(NAME gl_raster COMMAND gl_raster_test)
# guest.h's host-dependent paths, for this host and with ARM64's paths forced.
foreach(t guest_test guest_test_arm64_paths)
	add_executable(${t} runtime/test/guest_test.cpp runtime/src/cpu.cpp runtime/src/log.cpp)
	target_include_directories(${t} PRIVATE runtime/include)
	target_compile_options(${t} PRIVATE -Wall -Wextra)
	target_link_libraries(${t} PRIVATE Threads::Threads)
	add_test(NAME ${t} COMMAND ${t})
endforeach()
target_compile_definitions(guest_test_arm64_paths PRIVATE GUEST_TEST_FORCED RC_HOST_FLIPS_NAN_SIGN=1
	RC_HOST_ALIGNED_ATOMICS_ONLY=1)
add_executable(vfs_test hle/test/vfs_test.cpp hle/src/vfs.cpp hle/src/cp1252.cpp)
target_include_directories(vfs_test PRIVATE hle/include)
target_link_libraries(vfs_test PRIVATE rcruntime SDL3::SDL3)
add_test(NAME vfs COMMAND vfs_test)
# Link all of the HLE: the kernel32 APIs need its kernel objects, threads and clock.
add_executable(sync_test hle/test/sync_test.cpp)
target_link_libraries(sync_test PRIVATE hle rcruntime)
add_test(NAME sync COMMAND sync_test)
set_tests_properties(sync PROPERTIES TIMEOUT 60)
add_executable(file_test hle/test/file_test.cpp)
target_link_libraries(file_test PRIVATE hle rcruntime)
add_test(NAME file COMMAND file_test)
add_executable(named_test hle/test/named_test.cpp)
target_link_libraries(named_test PRIVATE hle rcruntime)
add_test(NAME named COMMAND named_test)
