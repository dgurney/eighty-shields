# Runs the static recompiler (tools/recomp) at configure time. The generated
# C++ is derived from the user's own copy of the game, so it is never checked
# in; it lands in the build tree and is regenerated when the recompiler, its
# metadata or the input binary changes.
set(RECOMP_DIR "${CMAKE_SOURCE_DIR}/tools")
set(RECOMP_OUT "${CMAKE_BINARY_DIR}/gen")
# The environment must match uv.lock: the decoder's version decides the output.
find_program(UV uv REQUIRED)
execute_process(COMMAND "${UV}" sync --project "${RECOMP_DIR}" --frozen --check --inexact
	RESULT_VARIABLE uv_check OUTPUT_QUIET ERROR_QUIET)
if(NOT uv_check EQUAL 0)
	message(FATAL_ERROR "The recompiler's Python environment is missing or doesn't match tools/uv.lock. "
		"Update it with:\n  uv sync --project tools --frozen")
endif()
if(CMAKE_HOST_WIN32)
	set(RECOMP_PYTHON "${RECOMP_DIR}/.venv/Scripts/python.exe")
else()
	set(RECOMP_PYTHON "${RECOMP_DIR}/.venv/bin/python")
endif()
file(GLOB RECOMP_TOOL_SOURCES CONFIGURE_DEPENDS "${RECOMP_DIR}/recomp/*.py")
# The decoder's version decides the output too, and the recompiler's data
# (what is recompiled, the libraries that are dropped, the reads that
# overrides are checked against) the rest.
file(GLOB_RECURSE recomp_data CONFIGURE_DEPENDS "${RECOMP_DIR}/recomp/data/*")
list(APPEND RECOMP_TOOL_SOURCES "${RECOMP_DIR}/uv.lock" ${recomp_data})

# recompile_module(<prefix> <input> <metadata> [OVERRIDES <file>] [NAMES
# <file>]): OVERRIDES lists hand-written functions that take the place of
# recompiled ones (tools/recomp/overrides.py); NAMES is such a list whose
# functions are not overridden, only named: for the header of its globals
# and imports, and the heap audit's functions (rc/audit.h).
function(recompile_module prefix input metadata)
	cmake_parse_arguments(PARSE_ARGV 3 arg "" "OVERRIDES;NAMES" "")
	set(out "${RECOMP_OUT}/${prefix}")
	set(stamp "${out}/.stamp")
	set(deps ${RECOMP_TOOL_SOURCES} "${metadata}" "${input}")
	set(extra_args "")
	if(arg_OVERRIDES)
		list(APPEND deps "${arg_OVERRIDES}")
		set(extra_args --overrides "${arg_OVERRIDES}")
	endif()
	if(arg_NAMES)
		list(APPEND deps "${arg_NAMES}")
		list(APPEND extra_args --names "${arg_NAMES}")
	endif()
	if(CIV3_STACK_AUDIT)
		list(APPEND extra_args --stack-audit)
	endif()
	if(CIV3_COVERAGE)
		list(APPEND extra_args --coverage)
	endif()
	if(CIV3_SHADOW AND arg_OVERRIDES)
		list(APPEND extra_args --shadow)
	endif()
	# The stamp holds the input's MD5, so switching installs regenerates even
	# when the other install's files are older than the stamp, and the
	# overrides list, the audit, coverage and the shadow check, so turning any
	# of them on or off does too.
	file(MD5 "${input}" input_md5)
	set(stamp_text "${input_md5} ${arg_OVERRIDES} ${arg_NAMES} ${CIV3_STACK_AUDIT} ${CIV3_COVERAGE} ${CIV3_SHADOW}")
	set(stale FALSE)
	if(NOT EXISTS "${stamp}")
		set(stale TRUE)
	else()
		file(READ "${stamp}" stamp_old)
		if(NOT stamp_old STREQUAL stamp_text)
			set(stale TRUE)
		endif()
		foreach(d ${deps})
			if("${d}" IS_NEWER_THAN "${stamp}")
				set(stale TRUE)
			endif()
		endforeach()
	endif()
	if(stale)
		message(STATUS "Recompiling ${input}")
		# Generate next to the output and copy only files whose contents
		# changed, so a recompiler change rebuilds just the affected code.
		# The output of the same inputs comes from the user's cache, where
		# another build directory or checkout may have kept it
		# (tools/recomp/cache.py).
		set(tmp "${out}.new")
		file(REMOVE_RECURSE "${tmp}")
		execute_process(
			COMMAND "${RECOMP_PYTHON}" -m recomp --input "${input}" --metadata "${metadata}"
				--prefix ${prefix} --out "${tmp}" --cache "${CIV3_CACHE_ROOT}/recomp" ${extra_args}
			WORKING_DIRECTORY "${RECOMP_DIR}"
			RESULT_VARIABLE rv)
		if(NOT rv EQUAL 0)
			message(FATAL_ERROR "recompiling ${input} failed")
		endif()
		file(GLOB old_files "${out}/*")
		foreach(f ${old_files})
			get_filename_component(name "${f}" NAME)
			if(NOT EXISTS "${tmp}/${name}")
				file(REMOVE "${f}")
			endif()
		endforeach()
		file(MAKE_DIRECTORY "${out}")
		file(GLOB new_files "${tmp}/*")
		foreach(f ${new_files})
			get_filename_component(name "${f}" NAME)
			file(COPY_FILE "${f}" "${out}/${name}" ONLY_IF_DIFFERENT)
		endforeach()
		file(REMOVE_RECURSE "${tmp}")
		file(WRITE "${stamp}" "${stamp_text}")
	endif()
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${deps})
	include("${out}/${prefix}_sources.cmake")
	string(TOUPPER ${prefix} up)
	set(${up}_GENERATED_SOURCES ${${up}_GENERATED_SOURCES} PARENT_SCOPE)
	set(RECOMP_OUT "${RECOMP_OUT}" PARENT_SCOPE)
endfunction()
