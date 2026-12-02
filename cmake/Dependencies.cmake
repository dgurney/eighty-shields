# Third-party libraries. SDL3 comes from the system when it is new enough,
# otherwise from a pinned source build. FFmpeg is built from pinned sources
# outside Windows (cmake/FFmpeg.cmake).
include(FetchContent)

# iOS builds always take SDL3 from source: the system's (Homebrew's)
# are macOS libraries.
if(NOT IOS AND NOT CIV3_SANITIZER STREQUAL "memory")
	find_package(SDL3 3.4 CONFIG QUIET)
endif()
if(NOT SDL3_FOUND)
	message(STATUS "SDL3 development files not found; building SDL3 from source")
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
	# Optional X11 extensions whose headers may be missing; not needed here.
	set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
	if(CIV3_SANITIZER STREQUAL "memory")
		# Headless MSan builds avoid uninstrumented host desktop, audio, and
		# device libraries; offscreen video and dummy audio remain enabled.
		set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
		foreach(opt IN ITEMS SDL_X11 SDL_WAYLAND SDL_DBUS SDL_PIPEWIRE SDL_PULSEAUDIO
				SDL_ALSA SDL_OSS SDL_JACK SDL_SNDIO SDL_KMSDRM SDL_LIBICONV
				SDL_LIBUDEV SDL_HIDAPI_LIBUSB)
			set(${opt} OFF CACHE BOOL "" FORCE)
		endforeach()
	endif()
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-3.4.18
		GIT_SHALLOW TRUE
		SYSTEM)
	FetchContent_MakeAvailable(SDL3)
endif()

find_package(Threads REQUIRED)

if(WIN32)
	# vcpkg's (vcpkg.json): FFmpeg's own build needs a POSIX shell and make.
	find_package(FFMPEG REQUIRED)
	list(GET FFMPEG_INCLUDE_DIRS 0 ffmpeg_include)
	cmake_path(GET ffmpeg_include PARENT_PATH ffmpeg_prefix)
	add_library(ffmpeg INTERFACE)
	target_include_directories(ffmpeg SYSTEM INTERFACE ${FFMPEG_INCLUDE_DIRS})
	target_link_libraries(ffmpeg INTERFACE ${FFMPEG_LIBRARIES})
else()
	include(cmake/FFmpeg.cmake)
endif()

# Off by default in CIV3_RELEASE builds; pass -DCIV3_DEBUG_OVERLAY=ON to include it there.
if(CIV3_RELEASE)
	set(civ3_debug_overlay_default OFF)
else()
	set(civ3_debug_overlay_default ON)
endif()
option(CIV3_DEBUG_OVERLAY "Build the egui debug overlay, opened with the key left of 1" ${civ3_debug_overlay_default})
