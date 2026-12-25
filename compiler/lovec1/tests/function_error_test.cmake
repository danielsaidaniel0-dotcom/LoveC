execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(compile_result EQUAL 0)
    message(FATAL_ERROR
        "Expected LoveC compilation to fail, but it succeeded.\n"
        "Source: ${SOURCE}\n"
        "${compile_output}\n${compile_error}"
    )
endif()

message(STATUS "Expected function compilation error detected: ${SOURCE}")
