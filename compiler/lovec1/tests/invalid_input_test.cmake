execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
)

if(result EQUAL 0)
    message(FATAL_ERROR "Invalid love_read program was accepted.")
endif()

set(combined_output "${output}\n${error}")
string(FIND "${combined_output}" "${EXPECTED_MESSAGE}" message_position)

if(message_position EQUAL -1)
    message(FATAL_ERROR
        "Expected diagnostic not found: ${EXPECTED_MESSAGE}\n${combined_output}")
endif()

message(STATUS "Invalid love_read program correctly rejected.")
