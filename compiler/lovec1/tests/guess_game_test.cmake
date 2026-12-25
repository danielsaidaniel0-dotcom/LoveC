execute_process(
    COMMAND "${LOVEC}" "${SOURCE}" -o "${PROGRAM}"
    RESULT_VARIABLE compile_result
    OUTPUT_VARIABLE compile_output
    ERROR_VARIABLE compile_error
)

if(NOT compile_result EQUAL 0)
    message(FATAL_ERROR
        "Guess game compilation failed:\n${compile_output}\n${compile_error}")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    INPUT_FILE "${INPUT}"
    RESULT_VARIABLE run_result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE run_error
)

if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "Guess game failed:\n${run_error}")
endif()

foreach(expected "Too low!" "Too high!" "You win!")
    string(FIND "${output}" "${expected}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing '${expected}' in output:\n${output}")
    endif()
endforeach()

message(STATUS "Interactive guessing game passed.")
