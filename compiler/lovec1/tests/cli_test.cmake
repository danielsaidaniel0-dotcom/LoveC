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

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "1.0.0")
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


# Basic module import
set(IMPORT_DIR "${TEST_DIR}/imports")
file(MAKE_DIRECTORY "${IMPORT_DIR}")

file(WRITE "${IMPORT_DIR}/main.lc" [=[
love_use math

love_fn main() -> int
    love_say add(10, 20)
    love_return 0
end
]=])

file(WRITE "${IMPORT_DIR}/math.lc" [=[
love_fn add(a: int, b: int) -> int
    love_return a + b
end
]=])

set(IMPORT_PROGRAM "${IMPORT_DIR}/import_program")

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/main.lc" -o "${IMPORT_PROGRAM}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${IMPORT_PROGRAM}")
    message(FATAL_ERROR "Basic module import compilation failed.")
endif()

execute_process(
    COMMAND "${IMPORT_PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "30")
    message(FATAL_ERROR "Basic module import runtime test failed.")
endif()

# Nested imports resolve relative to the importing module
set(NESTED_DIR "${IMPORT_DIR}/nested")
file(MAKE_DIRECTORY "${NESTED_DIR}")

file(WRITE "${NESTED_DIR}/main.lc" [=[
love_use math

love_fn main() -> int
    love_say answer()
    love_return 0
end
]=])

file(WRITE "${NESTED_DIR}/math.lc" [=[
love_use helpers

love_fn answer() -> int
    love_return get_value()
end
]=])

file(WRITE "${NESTED_DIR}/helpers.lc" [=[
love_fn get_value() -> int
    love_return 42
end
]=])

set(NESTED_PROGRAM "${NESTED_DIR}/nested_program")

execute_process(
    COMMAND "${LOVEC}" "${NESTED_DIR}/main.lc" -o "${NESTED_PROGRAM}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${NESTED_PROGRAM}")
    message(FATAL_ERROR "Nested module import compilation failed.")
endif()

execute_process(
    COMMAND "${NESTED_PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "42")
    message(FATAL_ERROR "Nested module import runtime test failed.")
endif()

# Repeated imports load the same module only once
file(WRITE "${IMPORT_DIR}/duplicate_import.lc" [=[
love_use math
love_use math

love_fn main() -> int
    love_say add(2, 3)
    love_return 0
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/duplicate_import.lc"
        --emit-llvm "${IMPORT_DIR}/duplicate_import.ll"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0")
    message(FATAL_ERROR "Repeated module import test failed.")
endif()

# Missing module
file(WRITE "${IMPORT_DIR}/missing_import.lc" [=[
love_use does_not_exist

love_fn main() -> int
    love_return 0
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/missing_import.lc"
        --emit-llvm "${IMPORT_DIR}/missing_import.ll"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Missing module was incorrectly accepted.")
endif()

# Circular imports
set(CYCLE_DIR "${IMPORT_DIR}/cycle")
file(MAKE_DIRECTORY "${CYCLE_DIR}")

file(WRITE "${CYCLE_DIR}/main.lc" [=[
love_use first

love_fn main() -> int
    love_return 0
end
]=])

file(WRITE "${CYCLE_DIR}/first.lc" [=[
love_use second
love_fn first_value() -> int
    love_return 1
end
]=])

file(WRITE "${CYCLE_DIR}/second.lc" [=[
love_use first
love_fn second_value() -> int
    love_return 2
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${CYCLE_DIR}/main.lc"
        --emit-llvm "${CYCLE_DIR}/cycle.ll"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Circular module import was incorrectly accepted.")
endif()

# Imported modules cannot define main
file(WRITE "${IMPORT_DIR}/bad_main.lc" [=[
love_use module_with_main

love_fn main() -> int
    love_return 0
end
]=])

file(WRITE "${IMPORT_DIR}/module_with_main.lc" [=[
love_fn main() -> int
    love_return 1
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/bad_main.lc"
        --emit-llvm "${IMPORT_DIR}/bad_main.ll"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Imported module defining main was accepted.")
endif()

# Duplicate function names across modules
file(WRITE "${IMPORT_DIR}/duplicate_functions.lc" [=[
love_use math
love_use other_math

love_fn main() -> int
    love_return 0
end
]=])

file(WRITE "${IMPORT_DIR}/other_math.lc" [=[
love_fn add(a: int, b: int) -> int
    love_return a - b
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/duplicate_functions.lc"
        --emit-llvm "${IMPORT_DIR}/duplicate_functions.ll"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Duplicate imported function names were accepted.")
endif()

# Imports are only valid at the top level
file(WRITE "${IMPORT_DIR}/nested_import.lc" [=[
love_fn main() -> int
    love_use math
    love_return 0
end
]=])

execute_process(
    COMMAND "${LOVEC}" "${IMPORT_DIR}/nested_import.lc"
        --emit-llvm "${IMPORT_DIR}/nested_import.ll"
    RESULT_VARIABLE result
)

if("${result}" STREQUAL "0")
    message(FATAL_ERROR "Nested love_use statement was accepted.")
endif()


# Shared dependency imported by two different modules
set(SHARED_DIR "${IMPORT_DIR}/shared_dependency")
file(MAKE_DIRECTORY "${SHARED_DIR}")

file(WRITE "${SHARED_DIR}/main.lc" [=[
love_use alpha
love_use beta

love_fn main() -> int
    love_say alpha_value() + beta_value()
    love_return 0
end
]=])

file(WRITE "${SHARED_DIR}/alpha.lc" [=[
love_use common

love_fn alpha_value() -> int
    love_return common_value() + 1
end
]=])

file(WRITE "${SHARED_DIR}/beta.lc" [=[
love_use common

love_fn beta_value() -> int
    love_return common_value() + 2
end
]=])

file(WRITE "${SHARED_DIR}/common.lc" [=[
love_fn common_value() -> int
    love_return 10
end
]=])

set(SHARED_PROGRAM "${SHARED_DIR}/shared_program")

execute_process(
    COMMAND "${LOVEC}" "${SHARED_DIR}/main.lc" -o "${SHARED_PROGRAM}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${SHARED_PROGRAM}")
    message(FATAL_ERROR "Shared module dependency compilation failed.")
endif()

execute_process(
    COMMAND "${SHARED_PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "23")
    message(FATAL_ERROR "Shared module dependency runtime test failed.")
endif()

# Import resolution when directory names contain spaces
set(SPACE_DIR "${IMPORT_DIR}/directory with spaces")
file(MAKE_DIRECTORY "${SPACE_DIR}")

file(WRITE "${SPACE_DIR}/main.lc" [=[
love_use math

love_fn main() -> int
    love_say multiply(6, 7)
    love_return 0
end
]=])

file(WRITE "${SPACE_DIR}/math.lc" [=[
love_fn multiply(a: int, b: int) -> int
    love_return a * b
end
]=])

set(SPACE_PROGRAM "${SPACE_DIR}/space_program")

execute_process(
    COMMAND "${LOVEC}" "${SPACE_DIR}/main.lc" -o "${SPACE_PROGRAM}"
    RESULT_VARIABLE result
)

if(NOT "${result}" STREQUAL "0" OR NOT EXISTS "${SPACE_PROGRAM}")
    message(FATAL_ERROR "Directory path with spaces compilation failed.")
endif()

execute_process(
    COMMAND "${SPACE_PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
)

if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "42")
    message(FATAL_ERROR "Directory path with spaces runtime test failed.")
endif()

message(STATUS "All LoveC CLI regression checks passed.")
