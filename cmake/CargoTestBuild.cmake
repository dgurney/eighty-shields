# Builds each workspace member's test programs as `cargo test -p <member>`
# will run them (the ctest fixture cargo_build), one member at a time, so
# that each member's own selection of features is built before the members'
# tests start side by side, which then build nothing:
#
#   cmake "-DPACKAGES=<member>;..." "-DCOMMAND=<cargo test command>"
#         -P CargoTestBuild.cmake

foreach(package IN LISTS PACKAGES)
	message(STATUS "${package}")
	execute_process(COMMAND ${COMMAND} --no-run -p ${package} RESULT_VARIABLE result)
	if(NOT result EQUAL 0)
		message(FATAL_ERROR "the tests of ${package} did not build (${result})")
	endif()
endforeach()
