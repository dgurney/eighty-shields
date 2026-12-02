# Compile the Vulkan shaders for presentation and the optional overlay.
# Rust embeds the SPIR-V and Metal shaders in the platform library.

set(SHADER_DIR "${CMAKE_SOURCE_DIR}/shaders")
set(SHADER_OUT "${CMAKE_BINARY_DIR}/gen/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT}")

find_program(GLSLANG_EXECUTABLE NAMES glslang glslangValidator)
set(GLSLANG_DEPENDS "")
if(NOT GLSLANG_EXECUTABLE)
	message(STATUS "glslang not found; building it from source for the shaders")
	include(ExternalProject)
	set(GLSLANG_HOST_DIR "${CMAKE_BINARY_DIR}/glslang-host")
	ExternalProject_Add(glslang_host
		# The release archive of this tag (matches the Vulkan 1.4.350 headers).
		URL https://github.com/KhronosGroup/glslang/archive/refs/tags/vulkan-sdk-1.4.350.0.tar.gz
		URL_HASH SHA256=a6885b1631fd77c89cd689b939cf2b3032c5ec13ee99250270d34bcad1efc10c
		DOWNLOAD_EXTRACT_TIMESTAMP TRUE
		PREFIX "${GLSLANG_HOST_DIR}"
		SOURCE_DIR "${GLSLANG_HOST_DIR}/source"
		BINARY_DIR "${GLSLANG_HOST_DIR}/build"
		# Only the GLSL front end and SPIR-V output are needed: no optimizer
		# (which would pull in SPIRV-Tools), HLSL, tests or install.
		CMAKE_ARGS
			-DCMAKE_BUILD_TYPE=Release
			-DBUILD_SHARED_LIBS=OFF
			-DBUILD_EXTERNAL=OFF
			-DENABLE_OPT=OFF
			-DENABLE_HLSL=OFF
			-DENABLE_GLSLANG_JS=OFF
			-DGLSLANG_TESTS=OFF
			-DGLSLANG_ENABLE_INSTALL=OFF
		BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target glslang-standalone
		INSTALL_COMMAND ""
		BUILD_BYPRODUCTS "${GLSLANG_HOST_DIR}/build/StandAlone/glslang${CMAKE_EXECUTABLE_SUFFIX}"
		EXCLUDE_FROM_ALL TRUE)
	set(GLSLANG_EXECUTABLE "${GLSLANG_HOST_DIR}/build/StandAlone/glslang${CMAKE_EXECUTABLE_SUFFIX}")
	set(GLSLANG_DEPENDS glslang_host "${GLSLANG_EXECUTABLE}")
endif()

set(shader_programs present)
if(CIV3_DEBUG_OVERLAY)
	list(APPEND shader_programs overlay)
endif()
foreach(program IN LISTS shader_programs)
	foreach(stage vert frag)
		set(src "${SHADER_DIR}/${program}.${stage}")
		set(spv "${SHADER_OUT}/${program}.${stage}.spv")
		add_custom_command(OUTPUT "${spv}"
			COMMAND "${GLSLANG_EXECUTABLE}" --quiet -V --target-env vulkan1.0 -o "${spv}" "${src}"
			DEPENDS "${src}" ${GLSLANG_DEPENDS}
			COMMENT "Compiling shader ${program}.${stage}"
			VERBATIM)
		list(APPEND ${program}_spirv "${spv}")
		set(${program}_${stage} "${spv}")
	endforeach()
endforeach()
