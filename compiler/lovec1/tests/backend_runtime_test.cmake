execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE ir_result
    OUTPUT_VARIABLE ir_output
    ERROR_VARIABLE ir_error
)

if(NOT ir_result EQUAL 0)
    message(FATAL_ERROR "LoveC IR generation failed:\n${ir_error}")
endif()

execute_process(
    COMMAND "${CLANG}" "${IR}" -o "${PROGRAM}"
    RESULT_VARIABLE clang_result
    ERROR_VARIABLE clang_error
)

if(NOT clang_result EQUAL 0)
    message(FATAL_ERROR "Clang compilation failed:\n${clang_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE run_output
    ERROR_VARIABLE run_error
)

if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "Program execution failed: ${run_result}\n${run_error}")
endif()

set(expected_output
"RIGHT SIDE EXECUTED
RIGHT SIDE EXECUTED
LoveC
SKIP TEST PASSED
EXECUTION TEST PASSED
")

if(NOT "${run_output}" STREQUAL "${expected_output}")
    message(FATAL_ERROR
        "Unexpected program output.\n"
        "Expected:\n${expected_output}\n"
        "Received:\n${run_output}"
    )
endif()

message(STATUS "Runtime integration test passed")
