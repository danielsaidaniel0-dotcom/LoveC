execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" "${IR}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR "Random compilation failed:\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND "${CLANG}" "${IR}" -o "${PROGRAM}"
    RESULT_VARIABLE clang_result
    OUTPUT_VARIABLE clang_output
    ERROR_VARIABLE clang_error
)

if(NOT clang_result EQUAL 0)
    message(FATAL_ERROR "Random LLVM compilation failed:\n${clang_output}\n${clang_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE run_error
)

if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "Random program failed:\n${output}\n${run_error}")
endif()

string(STRIP "${output}" output)
string(REPLACE "\n" ";" values "${output}")
list(LENGTH values value_count)

if(NOT value_count EQUAL 4)
    message(FATAL_ERROR "Expected 4 random values, got ${value_count}. Output: ${output}")
endif()

list(GET values 0 equal_value)
list(GET values 1 negative_value)
list(GET values 2 mixed_value)
list(GET values 3 positive_value)

if(NOT equal_value STREQUAL "5")
    message(FATAL_ERROR "love_random(5, 5) returned ${equal_value}")
endif()

if(negative_value LESS -10 OR negative_value GREATER -1)
    message(FATAL_ERROR "Negative range returned ${negative_value}")
endif()

if(mixed_value LESS -5 OR mixed_value GREATER 5)
    message(FATAL_ERROR "Mixed range returned ${mixed_value}")
endif()

if(positive_value LESS 1 OR positive_value GREATER 10)
    message(FATAL_ERROR "Positive range returned ${positive_value}")
endif()

message(STATUS "Random runtime ranges passed.")
