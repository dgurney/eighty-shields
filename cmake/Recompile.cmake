# Builds the static recompiler (tools/tester/crates/recomp) and runs it at
# configure time. The generated C++ is derived from the user's own copy of the
# game, so it is never checked in; it lands in the build tree and is regenerated
# when the recompiler, its metadata or the input binary changes.
set(RECOMP_OUT "${CMAKE_BINARY_DIR}/gen")
find_program(CARGO cargo REQUIRED)
# One build of it per checkout, in a place of its own, whatever the environment
# says of cargo's target directory. A build that has nothing to do takes no time:
# `civ3-tester all`, which has just been built, names its own.
set(RECOMP_TARGET "${CMAKE_SOURCE_DIR}/tools/tester/target" CACHE PATH "Where cargo builds the recompiler")
set(RECOMP "${RECOMP_TARGET}/release/recomp")
if(CMAKE_HOST_WIN32)
	set(RECOMP "${RECOMP_TARGET}/release/recomp.exe")
endif()
# --locked: the decoder's version decides the output.
execute_process(COMMAND "${CARGO}" build --release --locked -p civ3-recomp --target-dir "${RECOMP_TARGET}"
	WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tools/tester" RESULT_VARIABLE rv)
if(NOT rv EQUAL 0)
	message(FATAL_ERROR "building the recompiler failed")
endif()
file(GLOB_RECURSE RECOMP_TOOL_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/tester/crates/recomp/src/*.rs")
# The recompiler's data (what is recompiled, the libraries that are dropped, the
# reads that overrides are checked against) decides the output too.
file(GLOB_RECURSE recomp_data CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/tester/data/*")
list(APPEND RECOMP_TOOL_SOURCES "${CMAKE_SOURCE_DIR}/tools/tester/crates/recomp/Cargo.toml"
	"${CMAKE_SOURCE_DIR}/tools/tester/Cargo.lock" ${recomp_data})

# recompile_module(<prefix> <input> <metadata> [OVERRIDES <file>] [NAMES
# <file>]): OVERRIDES lists hand-written functions that take the place of
# recompiled ones (tools/tester/crates/recomp/src/overrides.rs); NAMES is such a list whose
# functions are not overridden, only named: for the header of its globals
# and imports, and the heap audit's functions (rc/audit.h).
function(recompile_module prefix input metadata)
	cmake_parse_arguments(PARSE_ARGV 3 arg "" "OVERRIDES;NAMES" "")
	set(out "${RECOMP_OUT}/${prefix}")
	set(stamp "${out}/.stamp")
	# jgl.dll's analysis of scratch registers reads the exe's too (registers.rs,
	# callers_reads).
	set(deps ${RECOMP_TOOL_SOURCES} "${RECOMP}" "${metadata}" "${input}" "${CIV3_EXE}")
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
		set(tmp "${out}.new")
		file(REMOVE_RECURSE "${tmp}")
		execute_process(
			COMMAND "${RECOMP}" --input "${input}" --metadata "${metadata}"
				--prefix ${prefix} --out "${tmp}" ${extra_args}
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
	# What both builds compile, and what only a build with the overrides and one
	# without do (tools/tester/crates/recomp/src/emit.rs).
	foreach(set GENERATED WITH WITHOUT)
		set(${up}_${set}_SOURCES ${${up}_${set}_SOURCES} PARENT_SCOPE)
	endforeach()
	set(RECOMP_OUT "${RECOMP_OUT}" PARENT_SCOPE)
endfunction()
