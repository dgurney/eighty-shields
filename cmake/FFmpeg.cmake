# FFmpeg, reduced to what Civ3's Bink 1 movies need (demuxer + video/audio
# decoders): a pinned release with everything else disabled. Always built
# rather than taken from the system, which may lack the Bink codecs or
# predate the API used (ch_layout, FFmpeg 5.1); the build is small.
include(ExternalProject)
set(FFMPEG_PREFIX ${CMAKE_BINARY_DIR}/ffmpeg)
include(ProcessorCount)
ProcessorCount(NPROC)
ExternalProject_Add(ffmpeg_build
	GIT_REPOSITORY https://github.com/FFmpeg/FFmpeg.git
	GIT_TAG n8.0.3
	GIT_SHALLOW TRUE
	UPDATE_DISCONNECTED TRUE
	PREFIX ${FFMPEG_PREFIX}
	CONFIGURE_COMMAND <SOURCE_DIR>/configure --prefix=<INSTALL_DIR>
		--disable-everything --disable-autodetect --disable-programs --disable-doc
		--disable-network --disable-avdevice --disable-avfilter --disable-swscale
		--disable-swresample
		--enable-static --disable-shared --enable-pic
		--enable-demuxer=bink --enable-decoder=bink,binkaudio_dct,binkaudio_rdft
		--enable-protocol=file
	BUILD_COMMAND make -j${NPROC}
	INSTALL_COMMAND make install
	BUILD_BYPRODUCTS
		<INSTALL_DIR>/lib/libavformat.a <INSTALL_DIR>/lib/libavcodec.a <INSTALL_DIR>/lib/libavutil.a)
ExternalProject_Get_Property(ffmpeg_build INSTALL_DIR)
file(MAKE_DIRECTORY ${INSTALL_DIR}/include)
add_library(ffmpeg INTERFACE)
add_dependencies(ffmpeg ffmpeg_build)
target_include_directories(ffmpeg SYSTEM INTERFACE ${INSTALL_DIR}/include)
target_link_libraries(ffmpeg INTERFACE
	${INSTALL_DIR}/lib/libavformat.a ${INSTALL_DIR}/lib/libavcodec.a ${INSTALL_DIR}/lib/libavutil.a
	Threads::Threads m)
