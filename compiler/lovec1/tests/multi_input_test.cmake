execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" -o "${PROGRAM}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR
        "Compilation failed:\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE run_error
)

if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "Program failed:\n${run_error}")
endif()

if(NOT output MATCHES "15")
    message(FATAL_ERROR "Integer input missing:\n${output}")
endif()

if(NOT output MATCHES "98.5")
    message(FATAL_ERROR "Float input missing:\n${output}")
endif()

if(NOT output MATCHES "LoveC")
    message(FATAL_ERROR "String input missing:\n${output}")
endif()

message(STATUS "Integer, float, and string input passed.")
