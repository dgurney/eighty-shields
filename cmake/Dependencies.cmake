# Third-party libraries. SDL3 comes from the system when it is new enough,
# otherwise from a pinned source build.
include(FetchContent)

# iOS builds always take SDL3 from source: the system's (Homebrew's)
# are macOS libraries.
if(NOT IOS)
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
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-3.4.18
		GIT_SHALLOW TRUE
		SYSTEM)
	# Position-independent, as the tests' programs that cargo links (PIE)
	# take the game's SDL3 too.
	set(CMAKE_POSITION_INDEPENDENT_CODE ON)
	FetchContent_MakeAvailable(SDL3)
	unset(CMAKE_POSITION_INDEPENDENT_CODE)
endif()

find_package(Threads REQUIRED)

# Off by default in CIV3_RELEASE builds; pass -DCIV3_DEBUG_OVERLAY=ON to include it there.
if(CIV3_RELEASE)
	set(civ3_debug_overlay_default OFF)
else()
	set(civ3_debug_overlay_default ON)
endif()
option(CIV3_DEBUG_OVERLAY "Build the egui debug overlay, opened with the key left of 1" ${civ3_debug_overlay_default})
