if(NOT DEFINED LOVEC OR NOT DEFINED SOURCE OR NOT DEFINED WORKDIR)
    message(FATAL_ERROR "Missing CLI test configuration.")
endif()

set(TEST_DIR "${WORKDIR}/cli_regression")
file(REMOVE_RECURSE "${TEST_DIR}")
file(MAKE_DIRECTORY "${TEST_DIR}")

set(TEST_SOURCE "${TEST_DIR}/program.lc")
configure_file("${SOURCE}" "${TEST_SOURCE}" COPYONLY)

# Help
execute_process(
    COMMAND "${LOVEC}" --help
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "Usage:")
    message(FATAL_ERROR "CLI help test failed.")
endif()

# Version
execute_process(
    COMMAND "${LOVEC}" --version
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "0.6.0-dev")
    message(FATAL_ERROR "CLI version test failed.")
endif()

# Default LLVM IR output
execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${TEST_SOURCE}.ll")
    message(FATAL_ERROR "Default LLVM IR generation test failed.")
endif()

# Explicit LLVM IR output
set(EXPLICIT_IR "${TEST_DIR}/explicit.ll")

execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" --emit-llvm "${EXPLICIT_IR}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${EXPLICIT_IR}")
    message(FATAL_ERROR "Explicit LLVM IR generation test failed.")
endif()

# Legacy positional LLVM IR output
set(LEGACY_IR "${TEST_DIR}/legacy.ll")

execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" "${LEGACY_IR}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${LEGACY_IR}")
    message(FATAL_ERROR "Legacy LLVM IR output test failed.")
endif()

# Native compilation and execution
set(PROGRAM "${TEST_DIR}/native_program")

execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" -o "${PROGRAM}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${PROGRAM}")
    message(FATAL_ERROR "Native compilation test failed.")
endif()

execute_process(
    COMMAND "${PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR
   NOT output MATCHES "LoveC CLI regression passed!")
    message(FATAL_ERROR "Native executable runtime test failed.")
endif()

# Missing source
execute_process(
    COMMAND "${LOVEC}" "${TEST_DIR}/missing.lc"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Missing source was incorrectly accepted.")
endif()

# Incomplete -o option
execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" -o
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Incomplete -o option was incorrectly accepted.")
endif()

# Unknown option
execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" --unknown "${TEST_DIR}/bad"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Unknown option was incorrectly accepted.")
endif()

# Source overwrite protection
file(READ "${TEST_SOURCE}" original_source)

execute_process(
    COMMAND "${LOVEC}" "${TEST_SOURCE}" --emit-llvm "${TEST_SOURCE}"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Source overwrite was incorrectly accepted.")
endif()

file(READ "${TEST_SOURCE}" final_source)

if(NOT original_source STREQUAL final_source)
    message(FATAL_ERROR "Source file changed during overwrite test.")
endif()

message(STATUS "All LoveC CLI regression checks passed.")
