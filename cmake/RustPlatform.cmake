# Cargo builds the Rust platform and its CXX bridges with the target
# compiler and C++ ABI used by the rest of the game.
find_program(CIV3_CARGO cargo REQUIRED)
set(rust_crate "${CMAKE_SOURCE_DIR}/platform")
set(rust_target_dir "${CMAKE_BINARY_DIR}/cargo-platform")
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
set(CIV3_RUST_TARGET "" CACHE STRING "Override the Rust target triple for the platform library")
if(CIV3_RUST_TARGET)
	set(rust_target "${CIV3_RUST_TARGET}")
endif()
string(REPLACE "-" "_" rust_env_target "${rust_target}")
string(TOUPPER "${rust_env_target}" rust_env_upper)
set(rust_env "CC_SHELL_ESCAPED_FLAGS=1" "CARGO_TARGET_DIR=${rust_target_dir}" "CXX_${rust_env_target}=${CMAKE_CXX_COMPILER}")
# Use the same FFmpeg headers as the native build. No FFmpeg archives are
# bundled in the Rust staticlib. CMake supplies the final native link.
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
list(APPEND rust_env ${rust_ffmpeg_env}
	"CIV3_PRESENT_VERT=${present_vert}" "CIV3_PRESENT_FRAG=${present_frag}")
set(rust_cxxflags "${CMAKE_CXX_FLAGS}")
if(CMAKE_CXX_COMPILER_TARGET)
	string(APPEND rust_cxxflags " --target=${CMAKE_CXX_COMPILER_TARGET}")
endif()
if(CMAKE_OSX_DEPLOYMENT_TARGET)
	if(IOS)
		list(APPEND rust_env "IPHONEOS_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
	else()
		list(APPEND rust_env "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
	endif()
endif()
if(civ3_sanitize)
	string(JOIN " " rust_sanitize_flags ${civ3_sanitize})
	string(APPEND rust_cxxflags " ${rust_sanitize_flags} -fno-omit-frame-pointer")
	if(CIV3_SANITIZER STREQUAL "memory")
		set(rust_instrument "-Zsanitizer=memory -Zsanitizer-memory-track-origins=2")
		string(APPEND rust_cxxflags " -stdlib=libc++ -nostdinc++ -isystem\"${msan_libcxx_prefix}/include/c++/v1\"")
	elseif(NOT CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
		set(rust_instrument "-Zsanitizer=address")
	endif()
	# Apple's clang ships an AddressSanitizer runtime that only accepts objects
	# from Apple's own compiler, so there the Rust code stays uninstrumented and
	# only the C++ side of the bridge is checked.
	if(rust_instrument)
		# Rust's sanitizer pass and instrumented standard library require nightly.
		# The final C++ link supplies the single sanitizer runtime for both languages.
		set(CIV3_RUST_SANITIZER_TOOLCHAIN nightly CACHE STRING "Rustup toolchain with rust-src for sanitizer builds")
		set(rust_toolchain "+${CIV3_RUST_SANITIZER_TOOLCHAIN}")
		set(rust_build_std -Zbuild-std)
		list(APPEND rust_env "CARGO_TARGET_${rust_env_upper}_RUSTFLAGS=${rust_instrument} -Zexternal-clangrt -Cforce-frame-pointers=yes")
	endif()
endif()
list(APPEND rust_env "CXXFLAGS_${rust_env_target}=${rust_cxxflags}")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
	set(rust_profile debug)
else()
	set(rust_profile release)
	set(rust_release --release)
endif()
set(rust_lib "${rust_target_dir}/${rust_target}/${rust_profile}/${CMAKE_STATIC_LIBRARY_PREFIX}civ3_platform${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(rust_headers
	"${rust_target_dir}/cxxbridge/civ3-audio/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-autotest/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-core/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-io/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-movie/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-net/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-render2d/src/bridge.rs.h"
	"${rust_target_dir}/cxxbridge/civ3-window/src/bridge.rs.h")
file(GLOB_RECURSE rust_sources CONFIGURE_DEPENDS
	"${rust_crate}/audio/src/*.rs" "${rust_crate}/autotest/src/*.rs" "${rust_crate}/core/src/*.rs"
	"${rust_crate}/io/src/*.rs" "${rust_crate}/movie/src/*.rs" "${rust_crate}/net/src/*.rs"
	"${rust_crate}/render2d/src/*.rs" "${rust_crate}/window/src/*.rs")
if(CIV3_DEBUG_OVERLAY)
	list(APPEND rust_features --features debug-overlay)
	list(APPEND rust_env "CIV3_OVERLAY_VERT=${overlay_vert}" "CIV3_OVERLAY_FRAG=${overlay_frag}")
	list(APPEND rust_headers "${rust_target_dir}/cxxbridge/civ3-overlay/src/bridge.rs.h")
	file(GLOB_RECURSE overlay_sources CONFIGURE_DEPENDS "${rust_crate}/overlay/src/*.rs")
	list(APPEND rust_sources ${overlay_sources} platform/overlay/Cargo.toml
		platform/overlay/build.rs platform/src/video/overlay_native.h
		${overlay_spirv} shaders/overlay.metal)
endif()
add_custom_command(OUTPUT "${rust_lib}" ${rust_headers}
	COMMAND "${CMAKE_COMMAND}" -E env ${rust_env} "${CIV3_CARGO}" ${rust_toolchain} build
		--manifest-path "${rust_crate}/Cargo.toml" --locked --target "${rust_target}" ${rust_build_std} ${rust_release} ${rust_features}
	DEPENDS ${rust_sources} platform/src/rust.rs platform/Cargo.toml platform/Cargo.lock
		platform/audio/Cargo.toml platform/audio/build.rs platform/src/audio/native.h platform/include/platform/audio.h
		platform/autotest/Cargo.toml platform/autotest/build.rs platform/src/core/autotest_native.h
		platform/core/Cargo.toml platform/core/build.rs platform/src/core/native.h
		platform/include/platform/log.h platform/include/platform/timer.h platform/include/platform/clock.h
		platform/io/Cargo.toml platform/io/build.rs platform/src/io/native.h
		platform/movie/Cargo.toml platform/movie/build.rs platform/src/video/movie_native.h
		platform/net/Cargo.toml platform/net/build.rs platform/src/net/native.h platform/include/platform/net.h
		platform/render2d/Cargo.toml platform/render2d/build.rs
		platform/window/Cargo.toml platform/window/build.rs platform/src/window/native.h
		${present_spirv} shaders/present.metal
	VERBATIM)
add_custom_target(build_rust_platform DEPENDS "${rust_lib}" ${rust_headers})
add_dependencies(build_rust_platform ffmpeg)
add_library(rust_platform STATIC IMPORTED)
set_target_properties(rust_platform PROPERTIES IMPORTED_LOCATION "${rust_lib}")
add_dependencies(rust_platform build_rust_platform)
target_link_libraries(rust_platform INTERFACE ffmpeg)
set_source_files_properties(platform/src/net/net_node.cpp PROPERTIES INCLUDE_DIRECTORIES
	"${CMAKE_SOURCE_DIR}/platform/src/net")
if(WIN32)
	target_link_libraries(rust_platform INTERFACE ws2_32 iphlpapi userenv dbghelp ntdll)
elseif(APPLE)
	target_link_libraries(rust_platform INTERFACE "-framework Security" "-framework SystemConfiguration")
else()
	target_link_libraries(rust_platform INTERFACE ${CMAKE_DL_LIBS} m Threads::Threads)
endif()
