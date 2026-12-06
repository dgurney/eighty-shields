# Tests cmake/BuildVersion.cmake across a regular repo, a worktree, a non-git
# directory, a non-git subdirectory of a repo, missing git, and unchanged runs.

string(RANDOM LENGTH 12 rand_tag)
set(work "${CMAKE_CURRENT_BINARY_DIR}/build_version_test_${rand_tag}")
file(MAKE_DIRECTORY "${work}")

function(cleanup)
	file(REMOVE_RECURSE "${work}")
endfunction()

function(fail msg)
	cleanup()
	message(FATAL_ERROR "build_version_test: ${msg}")
endfunction()

function(run_build_version git_bin src out expected)
	execute_process(COMMAND "${CMAKE_COMMAND}"
		"-DGIT=${git_bin}" "-DSOURCE=${src}" "-DTEMPLATE=${TEMPLATE}" "-DOUT=${out}"
		-P "${SCRIPT}"
		RESULT_VARIABLE res OUTPUT_VARIABLE out_log ERROR_VARIABLE err_log)
	if(NOT res EQUAL 0)
		fail("BuildVersion.cmake exited ${res}: ${out_log}${err_log}")
	endif()
	file(READ "${out}" content)
	string(FIND "${content}" "#define CIV3_BUILD_COMMIT \"${expected}\"" pos)
	if(pos EQUAL -1)
		fail("expected CIV3_BUILD_COMMIT '${expected}' in ${out}, got:\n${content}")
	endif()
endfunction()

# 1. Directory without .git falls back to "unknown".
set(nogit "${work}/nogit")
file(MAKE_DIRECTORY "${nogit}")
run_build_version("${GIT}" "${nogit}" "${work}/nogit.h" "unknown")

# 2. Missing git executable falls back to "unknown".
run_build_version("" "${nogit}" "${work}/missing_git.h" "unknown")

if(GIT)
	set(repo "${work}/repo")
	file(MAKE_DIRECTORY "${repo}")
	unset(ENV{GIT_DIR})
	unset(ENV{GIT_WORK_TREE})
	unset(ENV{GIT_COMMON_DIR})

	execute_process(COMMAND "${GIT}" init -q "${repo}" RESULT_VARIABLE r)
	if(NOT r EQUAL 0)
		fail("git init failed (${r})")
	endif()
	file(WRITE "${repo}/a.txt" "hello\n")
	execute_process(COMMAND "${GIT}" -C "${repo}" add a.txt RESULT_VARIABLE r)
	if(NOT r EQUAL 0)
		fail("git add failed (${r})")
	endif()
	execute_process(COMMAND "${GIT}" -C "${repo}"
		-c user.name=Test -c user.email=test@example.com -c commit.gpgsign=false
		commit -q -m "initial" RESULT_VARIABLE r)
	if(NOT r EQUAL 0)
		fail("git commit failed (${r})")
	endif()
	execute_process(COMMAND "${GIT}" -C "${repo}" rev-parse --short HEAD
		OUTPUT_VARIABLE expected_hash RESULT_VARIABLE r OUTPUT_STRIP_TRAILING_WHITESPACE)
	if(NOT r EQUAL 0 OR NOT expected_hash MATCHES "^[0-9a-f]+$")
		fail("unexpected short hash '${expected_hash}' (rc=${r})")
	endif()

	# 3. Regular git checkout produces its short hash.
	set(repo_h "${work}/repo.h")
	run_build_version("${GIT}" "${repo}" "${repo_h}" "${expected_hash}")

	# 4. Re-running on an unchanged commit leaves the file untouched.
	file(TOUCH_NOCREATE "${repo_h}")
	execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
	file(TIMESTAMP "${repo_h}" ts_before "%s")
	run_build_version("${GIT}" "${repo}" "${repo_h}" "${expected_hash}")
	file(TIMESTAMP "${repo_h}" ts_after "%s")
	if(NOT ts_before STREQUAL ts_after)
		fail("unchanged run modified ${repo_h} (${ts_before} -> ${ts_after})")
	endif()

	# 5. Subdirectory without its own .git falls back to "unknown" rather than walking up.
	set(sub "${repo}/sub")
	file(MAKE_DIRECTORY "${sub}")
	run_build_version("${GIT}" "${sub}" "${work}/sub.h" "unknown")

	# 6. Git worktree (.git is a file) produces the short hash.
	set(wt "${work}/wt")
	execute_process(COMMAND "${GIT}" -C "${repo}" worktree add -q --detach "${wt}" HEAD RESULT_VARIABLE r)
	if(NOT r EQUAL 0)
		fail("git worktree add failed (${r})")
	endif()
	run_build_version("${GIT}" "${wt}" "${work}/wt.h" "${expected_hash}")
endif()

cleanup()
