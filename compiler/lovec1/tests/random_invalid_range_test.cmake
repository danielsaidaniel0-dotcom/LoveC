execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR
        "Reversed range should compile; runtime check was expected.\n"
        "${compile_output}\n${compile_error}"
    )
endif()

execute_process(
    COMMAND "${CLANG}" "${IR}" -o "${PROGRAM}"
    RESULT_VARIABLE clang_result
    OUTPUT_VARIABLE clang_output
    ERROR_VARIABLE clang_error
)

if(NOT clang_result EQUAL 0)
    message(FATAL_ERROR
        "LLVM compilation failed.\n${clang_output}\n${clang_error}"
    )
endif()

execute_process(
    COMMAND "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE run_error
)

if(run_result EQUAL 0)
    message(FATAL_ERROR
        "Reversed random range unexpectedly succeeded."
    )
endif()

message(STATUS "Reversed random range was rejected at runtime.")
