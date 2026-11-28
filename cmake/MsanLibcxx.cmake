# MSan-instrumented libc++ and libc++abi for Clang MemorySanitizer builds.
# libunwind is intentionally omitted so unwinding uses the host unwinder
# (libgcc_s); an MSan-instrumented libunwind false-positives on its own
# inline-assembly register save (unw_getcontext) and overflows the stack on
# fatal reports.
#
# Cached in CIV3_CACHE_ROOT keyed on the Clang version and flags, like
# cmake/FFmpeg.cmake. Pass -DCIV3_MSAN_LIBCXX=<prefix> to use an existing
# installation instead.
set(CIV3_MSAN_LIBCXX "" CACHE PATH "Prefix of an MSan-instrumented libc++/libc++abi install")
if(CIV3_MSAN_LIBCXX)
	set(msan_libcxx_prefix "${CIV3_MSAN_LIBCXX}")
else()
	set(msan_libcxx_tag "llvmorg-${CMAKE_CXX_COMPILER_VERSION}")
	set(msan_libcxx_flags "libcxx;libcxxabi;MemoryWithOrigins;nounwind")
	string(SHA256 msan_libcxx_key "${msan_libcxx_tag};${msan_libcxx_flags};${CMAKE_SYSTEM_PROCESSOR}")
	string(SUBSTRING "${msan_libcxx_key}" 0 16 msan_libcxx_key)
	set(msan_libcxx_prefix "${CIV3_CACHE_ROOT}/libcxx-msan-${CMAKE_CXX_COMPILER_VERSION}-${msan_libcxx_key}")
	if(NOT EXISTS "${msan_libcxx_prefix}/.complete")
		message(STATUS "MSan libc++: building ${msan_libcxx_tag}, then keeping it in ${msan_libcxx_prefix}")
		find_program(msan_git git REQUIRED)
		find_program(msan_ninja ninja REQUIRED)
		include(ProcessorCount)
		ProcessorCount(msan_nproc)
		if(NOT msan_nproc)
			set(msan_nproc 4)
		endif()
		set(msan_work "${CMAKE_BINARY_DIR}/msan-libcxx")
		set(msan_src "${msan_work}/llvm")
		set(msan_build "${msan_work}/build")
		set(msan_install "${msan_work}/install")
		if(NOT EXISTS "${msan_src}/runtimes/CMakeLists.txt")
			file(REMOVE_RECURSE "${msan_src}")
			execute_process(
				COMMAND ${msan_git} clone --depth 1 --branch "${msan_libcxx_tag}"
					--filter=blob:none --sparse
					https://github.com/llvm/llvm-project.git "${msan_src}"
				COMMAND_ERROR_IS_FATAL ANY)
			execute_process(
				COMMAND ${msan_git} -C "${msan_src}" sparse-checkout set
					cmake libc libcxx libcxxabi llvm/cmake llvm/include/llvm/Config
					llvm/utils/llvm-lit runtimes
				COMMAND_ERROR_IS_FATAL ANY)
		endif()
		set(msan_slot_args "")
		if(CIV3_SLOT)
			foreach(lang C CXX)
				list(APPEND msan_slot_args "-DCMAKE_${lang}_COMPILER_LAUNCHER=${CIV3_SLOT}"
					"-DCMAKE_${lang}_LINKER_LAUNCHER=${CIV3_SLOT}\;--slots=2")
			endforeach()
		endif()
		execute_process(
			COMMAND ${CMAKE_COMMAND}
				-S "${msan_src}/runtimes" -B "${msan_build}" -G Ninja
				"-DCMAKE_MAKE_PROGRAM=${msan_ninja}"
				"-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
				"-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
				${msan_slot_args}
				-DCMAKE_BUILD_TYPE=Release
				"-DCMAKE_INSTALL_PREFIX=${msan_install}"
				"-DLLVM_ENABLE_RUNTIMES=libcxx;libcxxabi"
				-DLLVM_USE_SANITIZER=MemoryWithOrigins
				-DLIBCXXABI_USE_LLVM_UNWINDER=OFF
				-DLIBCXX_INCLUDE_TESTS=OFF
				-DLIBCXXABI_INCLUDE_TESTS=OFF
				-DLIBCXX_INCLUDE_BENCHMARKS=OFF
				-DLIBCXX_INSTALL_MODULES=OFF
			COMMAND_ERROR_IS_FATAL ANY)
		execute_process(
			COMMAND ${CMAKE_COMMAND} --build "${msan_build}" --parallel "${msan_nproc}"
			COMMAND_ERROR_IS_FATAL ANY)
		execute_process(
			COMMAND ${CMAKE_COMMAND} --install "${msan_build}"
			COMMAND_ERROR_IS_FATAL ANY)
		execute_process(
			COMMAND ${CMAKE_COMMAND} "-DFROM=${msan_install}" "-DTO=${msan_libcxx_prefix}"
				-P "${CMAKE_SOURCE_DIR}/cmake/KeepDir.cmake"
			COMMAND_ERROR_IS_FATAL ANY)
		file(REMOVE_RECURSE "${msan_work}")
	else()
		message(STATUS "MSan libc++: ${msan_libcxx_prefix}")
	endif()
endif()
if(NOT EXISTS "${msan_libcxx_prefix}/include/c++/v1" OR NOT EXISTS "${msan_libcxx_prefix}/lib/libc++.so")
	message(FATAL_ERROR "MSan libc++ not found in ${msan_libcxx_prefix}")
endif()
add_compile_options(
	$<$<COMPILE_LANGUAGE:CXX>:-stdlib=libc++>
	$<$<COMPILE_LANGUAGE:CXX>:-nostdinc++>
	"$<$<COMPILE_LANGUAGE:CXX>:-isystem${msan_libcxx_prefix}/include/c++/v1>"
	-Wno-unused-command-line-argument)
add_link_options(
	$<$<LINK_LANGUAGE:CXX>:-stdlib=libc++>
	"-L${msan_libcxx_prefix}/lib"
	"-Wl,-rpath,${msan_libcxx_prefix}/lib")
