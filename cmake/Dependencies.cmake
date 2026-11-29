# Third-party libraries. SDL3 comes from the system when it is new enough,
# otherwise from a pinned source build; FreeType from the system (from a
# pinned source build for iOS); TLSF,
# miniaudio and FFmpeg (cmake/FFmpeg.cmake) are always built from pinned
# sources.
include(FetchContent)

# iOS builds always take SDL3 and FreeType from source: the system's (Homebrew's)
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

if(IOS OR CIV3_SANITIZER STREQUAL "memory")
	# Only the TrueType rasteriser that gdi_text.cpp uses: no compressed fonts,
	# PNG glyphs or shaping.
	set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
	set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
	set(FT_ENABLE_ERROR_STRINGS OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(freetype
		URL https://download.savannah.gnu.org/releases/freetype/freetype-2.14.1.tar.xz
		URL_HASH SHA256=32427e8c471ac095853212a37aef816c60b42052d4d9e48230bab3bdf2936ccc
		DOWNLOAD_EXTRACT_TIMESTAMP TRUE
		EXCLUDE_FROM_ALL
		SYSTEM)
	FetchContent_MakeAvailable(freetype)
	add_library(Freetype::Freetype ALIAS freetype)
else()
	find_package(Freetype REQUIRED)
endif()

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

# Dear ImGui: the debug overlay (platform/include/platform/host/overlay.h), with its SDL3
# platform backend and the SDL_GPU and SDL_Renderer backends the presenters
# draw it with. Off by default in CIV3_RELEASE builds; pass
# -DCIV3_DEBUG_OVERLAY=ON to include it there.
if(civ3_release_build)
	set(civ3_debug_overlay_default OFF)
else()
	set(civ3_debug_overlay_default ON)
endif()
option(CIV3_DEBUG_OVERLAY "Build the debug overlay (Dear ImGui), opened with the key left of 1" ${civ3_debug_overlay_default})
if(CIV3_DEBUG_OVERLAY)
	FetchContent_Declare(imgui
		GIT_REPOSITORY https://github.com/ocornut/imgui.git
		GIT_TAG v1.92.8
		GIT_SHALLOW TRUE
		# No CMake project of its own; the sources are listed below.
		SOURCE_SUBDIR do-not-build)
	FetchContent_MakeAvailable(imgui)
	add_library(imgui STATIC
		${imgui_SOURCE_DIR}/imgui.cpp
		${imgui_SOURCE_DIR}/imgui_draw.cpp
		${imgui_SOURCE_DIR}/imgui_tables.cpp
		${imgui_SOURCE_DIR}/imgui_widgets.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
	target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
	target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
	target_link_libraries(imgui PUBLIC SDL3::SDL3)
endif()

# ENet: the network session's reliable, ordered transport over UDP and its
# sockets (platform/src/net/net_node.cpp). Built from its sources here rather than
# by its own CMake project, whose settings are directory-wide and which links
# Winsock only for MinGW. Every host the build targets has the POSIX calls
# that its unix.c asks about (Linux, macOS, iOS), or is Windows (win32.c).
FetchContent_Declare(enet
	GIT_REPOSITORY https://github.com/lsalzman/enet.git
	GIT_TAG 2662c0de09e36f2a2030ccc2c528a3e4c9e8138a # v1.3.18
	SOURCE_SUBDIR do-not-build)
FetchContent_MakeAvailable(enet)
add_library(enet STATIC
	${enet_SOURCE_DIR}/callbacks.c ${enet_SOURCE_DIR}/compress.c ${enet_SOURCE_DIR}/host.c
	${enet_SOURCE_DIR}/list.c ${enet_SOURCE_DIR}/packet.c ${enet_SOURCE_DIR}/peer.c
	${enet_SOURCE_DIR}/protocol.c ${enet_SOURCE_DIR}/unix.c ${enet_SOURCE_DIR}/win32.c)
target_include_directories(enet SYSTEM PUBLIC ${enet_SOURCE_DIR}/include)
if(WIN32)
	target_link_libraries(enet PUBLIC ws2_32 winmm)
else()
	target_compile_definitions(enet PRIVATE HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
		HAS_INET_PTON=1 HAS_INET_NTOP=1 HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()
if(CIV3_SANITIZER STREQUAL "address-undefined")
	# ENet 1.3.18 writes offsetof as (size_t)&((ENetProtocolHeader*)0)->sentTime
	# (protocol.c:1021, 1031) and shifts signed 1 by 31 in its fragment bitmap
	# (protocol.c:627, 631), and adds a zero fragment offset to a zero-length
	# packet's null data (protocol.c:1573).
	target_compile_options(enet PRIVATE -fno-sanitize=null,object-size,shift-base,pointer-overflow)
endif()
