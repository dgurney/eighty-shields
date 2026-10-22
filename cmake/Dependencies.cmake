# Third-party libraries. SDL3 comes from the system when it is new enough,
# otherwise from a pinned source build; FreeType always from the system; TLSF,
# miniaudio and FFmpeg (cmake/FFmpeg.cmake) are always built from pinned
# sources.
include(FetchContent)

find_package(SDL3 3.4 CONFIG QUIET)
if(NOT SDL3_FOUND)
	message(STATUS "SDL3 development files not found; building SDL3 from source")
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	# Optional X11 extensions whose headers may be missing; not needed here.
	set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-3.4.18
		GIT_SHALLOW TRUE
		SYSTEM)
	FetchContent_MakeAvailable(SDL3)
endif()

find_package(Freetype REQUIRED)

# TLSF: O(1) allocator used for guest heaps (HeapCreate/HeapAlloc).
FetchContent_Declare(tlsf
	GIT_REPOSITORY https://github.com/mattconte/tlsf.git
	GIT_TAG deff9ab509341f264addbd3c8ada533678591905)
FetchContent_MakeAvailable(tlsf)
add_library(tlsf STATIC ${tlsf_SOURCE_DIR}/tlsf.c)
target_include_directories(tlsf SYSTEM PUBLIC ${tlsf_SOURCE_DIR})

# miniaudio: WAV/MP3 decoding for the sound.dll replacement (SDL does the output).
FetchContent_Declare(miniaudio
	GIT_REPOSITORY https://github.com/mackron/miniaudio.git
	GIT_TAG 0.11.25
	GIT_SHALLOW TRUE
	# Only the single-header sources are used; skip miniaudio's own CMake project.
	SOURCE_SUBDIR do-not-build)
FetchContent_MakeAvailable(miniaudio)
add_library(miniaudio STATIC ${CMAKE_SOURCE_DIR}/cmake/miniaudio_impl.c)
target_include_directories(miniaudio SYSTEM PUBLIC ${miniaudio_SOURCE_DIR})
# Only the decoders; the same switches for every file that includes the header.
target_compile_definitions(miniaudio PUBLIC MA_NO_DEVICE_IO MA_NO_THREADING MA_NO_ENGINE MA_NO_NODE_GRAPH
	MA_NO_RESOURCE_MANAGER MA_NO_ENCODING MA_NO_GENERATION MA_NO_FLAC)
if(NOT WIN32)
	target_link_libraries(miniaudio PUBLIC m)
endif()

find_package(Threads REQUIRED)

if(WIN32)
	# vcpkg's (vcpkg.json): FFmpeg's own build needs a POSIX shell and make.
	find_package(FFMPEG REQUIRED)
	add_library(ffmpeg INTERFACE)
	target_include_directories(ffmpeg SYSTEM INTERFACE ${FFMPEG_INCLUDE_DIRS})
	target_link_libraries(ffmpeg INTERFACE ${FFMPEG_LIBRARIES})
else()
	include(cmake/FFmpeg.cmake)
endif()
