execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR "LoveC compilation failed:\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND "${CLANG}" "${IR}" -o "${PROGRAM}"
    RESULT_VARIABLE clang_result
    OUTPUT_VARIABLE clang_output
    ERROR_VARIABLE clang_error
)

if(NOT clang_result EQUAL 0)
    message(FATAL_ERROR "Clang compilation failed:\n${clang_output}\n${clang_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE actual
    ERROR_VARIABLE run_error
)

set(expected [=[
1
2
4
5
6
1
3
1
3
LOOP CONTROL PASSED
]=])

if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "Program execution failed:\n${run_error}")
endif()

if(NOT actual STREQUAL expected)
    message(FATAL_ERROR
        "Unexpected output.\nExpected:\n${expected}\nActual:\n${actual}")
endif()

message(STATUS "Loop control runtime test passed.")
