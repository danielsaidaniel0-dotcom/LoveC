if(NOT DEFINED LOVEC OR NOT DEFINED SOURCE OR NOT DEFINED PROGRAM)
    message(FATAL_ERROR "Missing required test arguments.")
endif()

execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" -o "${PROGRAM}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT "${compile_result}" STREQUAL "0")
    message(FATAL_ERROR
        "Compilation failed.\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND bash -c "ulimit -c 0; exec \"$1\"" _
            "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE run_output
    ERROR_VARIABLE run_error
)

if(NOT "${run_result}" STREQUAL "0")
    message(FATAL_ERROR
        "Program failed.\n${run_output}\n${run_error}")
endif()

set(expected_output "")
string(APPEND expected_output "0\n")
string(APPEND expected_output "0\n")
string(APPEND expected_output "0\n")
string(APPEND expected_output "0\n")

if(NOT "${run_output}" STREQUAL "${expected_output}")
    message(FATAL_ERROR
        "Unexpected output.\nExpected:\n${expected_output}\nActual:\n${run_output}")
endif()
