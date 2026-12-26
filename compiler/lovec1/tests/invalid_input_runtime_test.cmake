execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR
        "LoveC compilation failed:\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND "${CLANG}" "${IR}" -o "${PROGRAM}"
    RESULT_VARIABLE clang_result
    OUTPUT_VARIABLE clang_output
    ERROR_VARIABLE clang_error
)

if(NOT clang_result EQUAL 0)
    message(FATAL_ERROR
        "Clang compilation failed:\n${clang_output}\n${clang_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE actual_output
    ERROR_VARIABLE run_error
)

if(NOT run_result EQUAL 1)
    message(FATAL_ERROR
        "Expected exit code 1 for invalid input, got: ${run_result}")
endif()

set(expected_output "Enter a number:\nInvalid integer input.\n")

if(NOT actual_output STREQUAL expected_output)
    message(FATAL_ERROR
        "Unexpected output.\nExpected:\n${expected_output}\nActual:\n${actual_output}")
endif()

message(STATUS "Invalid integer input runtime test passed.")
