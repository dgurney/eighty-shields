# The build's git commit hash (CMakeLists.txt, "The build's version"), run as
# a step of every build: writes build_version.h from its template only when
# the commit hash changed, so unchanged commits compile and link nothing.
#
#   cmake -DGIT=<git or empty> -DSOURCE=<source dir> -DTEMPLATE=<.h.in>
#         -DOUT=<header> -P BuildVersion.cmake

set(civ3_git_commit "")
if(GIT AND EXISTS "${SOURCE}/.git")
	unset(ENV{GIT_DIR})
	unset(ENV{GIT_WORK_TREE})
	unset(ENV{GIT_COMMON_DIR})
	execute_process(COMMAND "${GIT}" -C "${SOURCE}" rev-parse --short HEAD
		OUTPUT_VARIABLE civ3_git_commit RESULT_VARIABLE commit_result
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
	if(NOT commit_result EQUAL 0)
		set(civ3_git_commit "")
	endif()
endif()
if(NOT civ3_git_commit MATCHES "^[0-9a-f]+$")
	set(civ3_git_commit "unknown")
endif()

# configure_file leaves a file that it would write the same untouched.
configure_file("${TEMPLATE}" "${OUT}" @ONLY)
