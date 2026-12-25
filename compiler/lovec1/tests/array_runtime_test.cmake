
if(NOT DEFINED LOVEC OR NOT DEFINED SOURCE OR NOT DEFINED PROGRAM)
    message(FATAL_ERROR "Missing required array test arguments.")
endif()

execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" -o "${PROGRAM}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(EXPECT_MODE STREQUAL "compile_failure")
    if("${compile_result}" STREQUAL "0")
        message(FATAL_ERROR "Expected compilation to fail.\n${compile_output}")
    endif()

    set(all_output "${compile_output}\n${compile_error}")

    if(DEFINED EXPECTED_MESSAGE)
        string(FIND "${all_output}" "${EXPECTED_MESSAGE}" found)
        if(found EQUAL -1)
            message(FATAL_ERROR
                "Expected diagnostic not found: ${EXPECTED_MESSAGE}\n${all_output}")
        endif()
    endif()

    return()
endif()

if(NOT "${compile_result}" STREQUAL "0")
    message(FATAL_ERROR
        "Array program compilation failed.\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND bash -c "ulimit -c 0; exec \"$1\"" _
            "${PROGRAM}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE run_output
    ERROR_VARIABLE run_error
)

if(EXPECT_MODE STREQUAL "runtime_failure")
    if("${run_result}" STREQUAL "0")
        message(FATAL_ERROR
            "Expected runtime failure, but program exited successfully.")
    endif()

    return()
endif()

if(NOT "${run_result}" STREQUAL "0")
    message(FATAL_ERROR
        "Array program failed at runtime.\n${run_output}\n${run_error}")
endif()

if(NOT "${run_output}" STREQUAL "${EXPECTED_OUTPUT}")
    message(FATAL_ERROR
        "Unexpected output.\nExpected:\n${EXPECTED_OUTPUT}\nActual:\n${run_output}")
endif()
