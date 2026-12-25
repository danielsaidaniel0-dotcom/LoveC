execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(compile_result EQUAL 0)
    message(FATAL_ERROR
        "Invalid loop-control statement was accepted:\n${compile_output}")
endif()

message(STATUS "Invalid loop-control statement correctly rejected.")
