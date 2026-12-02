# FFmpeg, reduced to Civ3's Bink 1 movies: a pinned release with everything
# else disabled. Always built
# rather than taken from the system, which may lack the Bink codecs or
# predate the API used (ch_layout, FFmpeg 5.1); the build is small.
#
# Downloading it takes far longer than building it, and every build
# directory and worktree would do both, so the libraries are kept in the
# user's cache (CIV3_CACHE_ROOT), keyed on the tag, the configure flags and
# the compiler: a build directory whose key is there uses them and builds
# nothing, and the first one to build a key adds it.
set(FFMPEG_TAG n9.1)
set(FFMPEG_FLAGS
	--disable-everything --disable-autodetect --disable-programs --disable-doc
	--disable-network --disable-avdevice --disable-avfilter --disable-swscale
	--disable-swresample
	--enable-static --disable-shared --enable-pic
	--enable-demuxer=bink --enable-decoder=bink,binkaudio_dct,binkaudio_rdft
	--enable-protocol=file
	# The build's own compiler, which the key names; FFmpeg would take gcc.
	--cc=${CMAKE_C_COMPILER})
if(civ3_sanitize)
	string(JOIN " " ffmpeg_instrumentation ${civ3_sanitize})
	list(APPEND FFMPEG_FLAGS "--extra-cflags=${ffmpeg_instrumentation} -fno-sanitize-recover=all -fno-omit-frame-pointer"
		"--extra-ldflags=${ffmpeg_instrumentation}")
	if(CIV3_SANITIZER STREQUAL "memory")
		list(APPEND FFMPEG_FLAGS --disable-asm)
	endif()
endif()
if(IOS)
	# The iOS SDK the build targets (device or simulator), for which FFmpeg's
	# configure can't run its test programs. Its ARM64 assembly is Linux's
	# and macOS's, which iOS shares.
	set(ffmpeg_sysroot "${CMAKE_OSX_SYSROOT}")
	if(NOT IS_ABSOLUTE "${ffmpeg_sysroot}")
		execute_process(COMMAND xcrun --sdk "${ffmpeg_sysroot}" --show-sdk-path
			OUTPUT_VARIABLE ffmpeg_sysroot OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
	endif()
	set(ffmpeg_target_flags -arch arm64 -isysroot ${ffmpeg_sysroot})
	if(ffmpeg_sysroot MATCHES "[Ss]imulator")
		list(APPEND ffmpeg_target_flags -mios-simulator-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET})
	else()
		list(APPEND ffmpeg_target_flags -miphoneos-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET})
	endif()
	list(JOIN ffmpeg_target_flags " " ffmpeg_target_flags)
	list(APPEND FFMPEG_FLAGS --enable-cross-compile --target-os=darwin --arch=aarch64
		"--extra-cflags=${ffmpeg_target_flags}" "--extra-ldflags=${ffmpeg_target_flags}")
endif()
# Keep the same cache key whether or not the compiler takes a slot.
string(SHA256 ffmpeg_key "${FFMPEG_TAG};${FFMPEG_FLAGS};${CMAKE_C_COMPILER_ID};${CMAKE_C_COMPILER_VERSION};${CMAKE_SYSTEM_PROCESSOR}")
string(SUBSTRING "${ffmpeg_key}" 0 16 ffmpeg_key)
set(FFMPEG_CACHED "${CIV3_CACHE_ROOT}/ffmpeg-${FFMPEG_TAG}-${ffmpeg_key}")

add_library(ffmpeg INTERFACE)
if(EXISTS "${FFMPEG_CACHED}/.complete")
	message(STATUS "FFmpeg: ${FFMPEG_CACHED}")
	set(INSTALL_DIR "${FFMPEG_CACHED}")
else()
	message(STATUS "FFmpeg: building, then keeping it in ${FFMPEG_CACHED}")
	include(ExternalProject)
	include(ProcessorCount)
	ProcessorCount(NPROC)
	set(ffmpeg_build_dir "${CMAKE_BINARY_DIR}/ffmpeg/src/ffmpeg_build-build")
	if(CIV3_SLOT)
		# FFmpeg word-splits its compiler command. A relative wrapper also works
		# when the compiler or the user's cache lives in a path with spaces.
		function(ffmpeg_slot_wrapper name program)
			string(REPLACE "'" "'\"'\"'" slot_shell "${CIV3_SLOT}")
			string(REPLACE "'" "'\"'\"'" program_shell "${program}")
			file(CONFIGURE OUTPUT "${ffmpeg_build_dir}/${name}"
				CONTENT "#!/bin/sh\nexec '${slot_shell}' '${program_shell}' \"$@\"\n")
			file(CHMOD "${ffmpeg_build_dir}/${name}"
				PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
		endfunction()
		ffmpeg_slot_wrapper(civ3-ffmpeg-cc "${CMAKE_C_COMPILER}")
		list(REMOVE_ITEM FFMPEG_FLAGS "--cc=${CMAKE_C_COMPILER}")
		list(APPEND FFMPEG_FLAGS --cc=./civ3-ffmpeg-cc)
		find_program(ffmpeg_nasm nasm)
		if(ffmpeg_nasm)
			ffmpeg_slot_wrapper(civ3-ffmpeg-nasm "${ffmpeg_nasm}")
			list(APPEND FFMPEG_FLAGS --x86asmexe=./civ3-ffmpeg-nasm)
		endif()
	endif()
	ExternalProject_Add(ffmpeg_build
		GIT_REPOSITORY https://github.com/FFmpeg/FFmpeg.git
		GIT_TAG ${FFMPEG_TAG}
		GIT_SHALLOW TRUE
		UPDATE_DISCONNECTED TRUE
		PREFIX ${CMAKE_BINARY_DIR}/ffmpeg
		BINARY_DIR "${ffmpeg_build_dir}"
		INSTALL_DIR "${CMAKE_BINARY_DIR}/ffmpeg/install-${ffmpeg_key}"
		CONFIGURE_COMMAND <SOURCE_DIR>/configure --prefix=<INSTALL_DIR> ${FFMPEG_FLAGS}
		BUILD_COMMAND make -j${NPROC}
		INSTALL_COMMAND make install
		INSTALL_BYPRODUCTS
			<INSTALL_DIR>/lib/libavformat.a <INSTALL_DIR>/lib/libavcodec.a <INSTALL_DIR>/lib/libavutil.a)
	ExternalProject_Get_Property(ffmpeg_build INSTALL_DIR)
	# This build links its own copy; the next build directory to configure
	# takes the cache's.
	ExternalProject_Add_Step(ffmpeg_build keep
		COMMAND ${CMAKE_COMMAND} -DFROM=<INSTALL_DIR> -DTO=${FFMPEG_CACHED} -P ${CMAKE_SOURCE_DIR}/cmake/KeepDir.cmake
		DEPENDEES install)
	add_dependencies(ffmpeg ffmpeg_build)
	file(MAKE_DIRECTORY ${INSTALL_DIR}/include)
endif()
set(ffmpeg_prefix "${INSTALL_DIR}")
target_include_directories(ffmpeg SYSTEM INTERFACE ${INSTALL_DIR}/include)
target_link_libraries(ffmpeg INTERFACE
	${INSTALL_DIR}/lib/libavformat.a ${INSTALL_DIR}/lib/libavcodec.a ${INSTALL_DIR}/lib/libavutil.a
	Threads::Threads m)
