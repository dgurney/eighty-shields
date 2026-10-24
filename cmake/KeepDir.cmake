# cmake -DFROM=<dir> -DTO=<dir> -P KeepDir.cmake: copies FROM to TO, a
# directory of the user's cache that other build directories read, unless
# TO is there already. The copy is made next to TO and renamed into place,
# with its .complete marker, so that a build reading TO never sees it half
# copied, and two builds keeping the same TO at once both succeed.
if(EXISTS "${TO}/.complete")
	return()
endif()
string(RANDOM LENGTH 8 tag)
set(tmp "${TO}.tmp-${tag}")
get_filename_component(parent "${TO}" DIRECTORY)
file(MAKE_DIRECTORY "${parent}")
file(COPY "${FROM}/" DESTINATION "${tmp}")
file(TOUCH "${tmp}/.complete")
# rename(2) does not replace a directory that is not empty (NO_REPLACE's
# renameat2 is not everywhere).
file(RENAME "${tmp}" "${TO}" RESULT result)
if(NOT result STREQUAL "0")
	# Another build kept it first.
	file(REMOVE_RECURSE "${tmp}")
endif()
