# A second release of a game heap block must end the process with a diagnostic.
execute_process(COMMAND "${HEAP_TEST}" double_release RESULT_VARIABLE result ERROR_VARIABLE err)
if(result EQUAL 0 OR NOT err MATCHES "fatal: cannot free untracked game heap address 0x[0-9a-f]+")
	message(FATAL_ERROR "double release returned ${result}: ${err}")
endif()
