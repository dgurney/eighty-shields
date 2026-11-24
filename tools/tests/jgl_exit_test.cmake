# rule_tests_reference --jgl-exit records status 4 for jgl's 0x1004df00.
execute_process(COMMAND "${RULE_TESTS}" --game-dir "${CIV3_DIR}" --jgl-exit
	RESULT_VARIABLE status ERROR_VARIABLE diagnostic)
if(NOT status STREQUAL "4")
	message(FATAL_ERROR "Expected jgl's exit status 4, got ${status}\n${diagnostic}")
endif()
