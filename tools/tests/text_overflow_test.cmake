# A text copy that does not fit its field ends the process with its message.
execute_process(COMMAND "${TEXT_TEST}" overflow RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(result EQUAL 0)
	message(FATAL_ERROR "the copy past the field went on")
endif()
if(NOT "${out}${err}" MATCHES "5 bytes of text for a field of 4")
	message(FATAL_ERROR "no message of the copy past the field: ${out}${err}")
endif()
