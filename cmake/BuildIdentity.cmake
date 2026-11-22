# The build's identity (CMakeLists.txt, "The build's identity"), run as a
# step of every build: writes net_identity.h from its template only when what
# it holds changed, so that a build of an unchanged tree compiles and links
# nothing again.
#
#   cmake -DBASH=<bash or empty> -DSOURCE=<source dir> -DTEMPLATE=<.h.in>
#         -DOUT=<header> -DEXE_MD5=<md5> -DJGL_MD5=<md5> -P BuildIdentity.cmake

set(civ3_inputs_key "")
set(inputs_error "no bash")
if(BASH)
	execute_process(COMMAND "${BASH}" "${SOURCE}/tools/hooks/inputs-tree.sh" --worktree "${SOURCE}"
		OUTPUT_VARIABLE civ3_inputs_key RESULT_VARIABLE inputs_result ERROR_VARIABLE inputs_error
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_STRIP_TRAILING_WHITESPACE)
	if(NOT inputs_result EQUAL 0)
		set(civ3_inputs_key "")
	endif()
endif()
# A key that could not be taken is "unknown", which platform/src/net_node.cpp
# reads as a build that can't be compared with another.
if(NOT civ3_inputs_key MATCHES "^[0-9a-f]+$")
	set(civ3_inputs_key "unknown")
endif()
set(exe_md5 "${EXE_MD5}")
set(jgl_md5 "${JGL_MD5}")

set(before "")
if(EXISTS "${OUT}")
	file(READ "${OUT}" before)
endif()
# configure_file leaves a file that it would write the same untouched.
configure_file("${TEMPLATE}" "${OUT}" @ONLY)
file(READ "${OUT}" after)
if(NOT before STREQUAL after)
	if(civ3_inputs_key STREQUAL "unknown")
		message(WARNING "The source tree's inputs key (tools/hooks/inputs-tree.sh, which needs bash and git) "
			"could not be taken (${inputs_error}): this build can't be compared with another, so network "
			"games refuse such builds unless both players allow them ([Network] AllowUncomparedBuilds in "
			"civ3remaster.ini)")
	else()
		message(STATUS "The build's inputs key: ${civ3_inputs_key}")
	endif()
endif()
