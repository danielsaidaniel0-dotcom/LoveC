cmake_minimum_required(VERSION 3.20)

project(LoveC VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ZLIB REQUIRED MODULE)
find_package(zstd REQUIRED CONFIG)

message(STATUS "LoveC 1.0.0 release build")

if(WIN32)
    # Fedora MinGW cross-build: avoid importing LLVMExports.cmake,
    # which references optional Windows LLVM utility executables.
    set(LOVE_LLVM_ROOT
        "/usr/x86_64-w64-mingw32/sys-root/mingw"
    )

    set(LLVM_INCLUDE_DIRS "${LOVE_LLVM_ROOT}/include")
    set(LLVM_PACKAGE_VERSION "23.1.1")
    set(LLVM_DEFINITIONS
        "-D_GLIBCXX_USE_CXX11_ABI=1 -D_FILE_OFFSET_BITS=64 -D__STDC_CONSTANT_MACROS -D__STDC_FORMAT_MACROS -D__STDC_LIMIT_MACROS"
    )

    separate_arguments(
        LOVE_LLVM_DEFINITIONS
        NATIVE_COMMAND
        "${LLVM_DEFINITIONS}"
    )

    message(STATUS "Using Windows LLVM ${LLVM_PACKAGE_VERSION}")
    message(STATUS "Windows LLVM root: ${LOVE_LLVM_ROOT}")

    if(NOT EXISTS "${LLVM_INCLUDE_DIRS}/llvm/IR/Module.h")
        message(FATAL_ERROR "Windows LLVM headers were not found.")
    endif()
else()
    find_package(LLVM REQUIRED CONFIG)

    separate_arguments(
        LOVE_LLVM_DEFINITIONS
        NATIVE_COMMAND
        "${LLVM_DEFINITIONS}"
    )

    message(STATUS "Using LLVM ${LLVM_PACKAGE_VERSION}")
    message(STATUS "LLVM directory: ${LLVM_DIR}")

    llvm_map_components_to_libnames(LLVM_LIBS
        Core
        Support
        Analysis
        Target
        TargetParser
        MC
        MCParser
        MCDisassembler
        Object
        BinaryFormat
        DebugInfoCodeView
        ProfileData
        CodeGen
        AsmPrinter
        AsmParser
        native
        nativecodegen
    )
endif()

add_library(lovec1_frontend
    src/lexer.cpp
    src/parser.cpp
    src/semantic.cpp
)

target_include_directories(lovec1_frontend
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_include_directories(lovec1_frontend SYSTEM PRIVATE
    ${LLVM_INCLUDE_DIRS}
)

target_compile_definitions(lovec1_frontend PRIVATE
    ${LOVE_LLVM_DEFINITIONS}
)

# Fedora MinGW cross-build: use the installed Windows static LLVM
# component archives because the shared DLL does not export the C++ API.
if(WIN32)
    file(GLOB LOVE_LLVM_STATIC_LIBS
        "/usr/x86_64-w64-mingw32/sys-root/mingw/lib/libLLVM*.a"
    )
    list(FILTER LOVE_LLVM_STATIC_LIBS EXCLUDE REGEX "\\.dll\\.a$")
    list(SORT LOVE_LLVM_STATIC_LIBS)

    list(LENGTH LOVE_LLVM_STATIC_LIBS LOVE_LLVM_STATIC_COUNT)
    if(LOVE_LLVM_STATIC_COUNT EQUAL 0)
        message(FATAL_ERROR "No Windows static LLVM archives were found.")
    endif()

    message(STATUS "Using ${LOVE_LLVM_STATIC_COUNT} Windows static LLVM archives")
    set(LOVE_LLVM_LINK_LIBS ${LOVE_LLVM_STATIC_LIBS})
else()
    set(LOVE_LLVM_LINK_LIBS ${LLVM_LIBS})
endif()

# GNU ld supports archive groups. Apple's linker does not.
# MinGW uses GNU ld, so its static LLVM archives retain group linking.
set(LOVE_LLVM_LINK_GROUP_OPTIONS)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT APPLE)
    list(APPEND LOVE_LLVM_LINK_GROUP_OPTIONS
        "-Wl,--start-group"
    )
    set(LOVE_LLVM_LINK_GROUP_END "-Wl,--end-group")
else()
    set(LOVE_LLVM_LINK_GROUP_END "")
endif()


add_library(lovec1_codegen
    src/codegen.cpp
)

target_include_directories(lovec1_codegen
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_include_directories(lovec1_codegen SYSTEM PRIVATE
    ${LLVM_INCLUDE_DIRS}
)

target_compile_definitions(lovec1_codegen PRIVATE
    ${LOVE_LLVM_DEFINITIONS}
)

target_link_libraries(lovec1_codegen
    PUBLIC lovec1_frontend
    PRIVATE
        ${LOVE_LLVM_LINK_GROUP_OPTIONS}
        ${LOVE_LLVM_LINK_LIBS}
        ${LOVE_LLVM_LINK_GROUP_END}
)

# Windows LLVM static archives require zlib and the Windows NT API.
if(WIN32)
    if(NOT TARGET ZLIB::ZLIB)
        message(FATAL_ERROR "ZLIB::ZLIB target is unavailable.")
    endif()

    target_link_libraries(lovec1_codegen PRIVATE
        ZLIB::ZLIB
        ntdll
        bcrypt
    )
endif()

add_executable(lovec1
    src/main.cpp
)

target_include_directories(lovec1 SYSTEM PRIVATE
    ${LLVM_INCLUDE_DIRS}
)

target_compile_definitions(lovec1 PRIVATE
    ${LOVE_LLVM_DEFINITIONS}
)

target_link_libraries(lovec1
    PRIVATE
        lovec1_codegen
        ${LOVE_LLVM_LINK_GROUP_OPTIONS}
        ${LOVE_LLVM_LINK_LIBS}
        ${LOVE_LLVM_LINK_GROUP_END}
)

# ==================================================
# LOVEC LANGUAGE SERVER
# ==================================================

add_executable(lovec-lsp
    src/lsp_main.cpp
)

target_include_directories(lovec-lsp SYSTEM PRIVATE
    ${LLVM_INCLUDE_DIRS}
)

target_compile_definitions(lovec-lsp PRIVATE
    ${LOVE_LLVM_DEFINITIONS}
)

target_link_libraries(lovec-lsp
    PRIVATE
        lovec1_frontend
        ${LOVE_LLVM_LINK_GROUP_OPTIONS}
        ${LOVE_LLVM_LINK_LIBS}
        ${LOVE_LLVM_LINK_GROUP_END}
)

if(WIN32)
    target_link_libraries(lovec-lsp PRIVATE
        ZLIB::ZLIB
        ntdll
        bcrypt
    )
endif()

# ==================================================
# TESTING
# ==================================================

if(NOT CMAKE_CROSSCOMPILING)
enable_testing()

add_executable(lexer_test
    tests/lexer_test.cpp
)

target_link_libraries(lexer_test PRIVATE lovec1_frontend)

add_test(
    NAME lexer_regression
    COMMAND lexer_test
)

add_executable(parser_test
    tests/parser_test.cpp
)

target_link_libraries(parser_test PRIVATE lovec1_frontend)

add_test(
    NAME parser_regression
    COMMAND parser_test
)

add_executable(semantic_test
    tests/semantic_test.cpp
)

target_link_libraries(semantic_test PRIVATE lovec1_frontend)

add_test(
    NAME semantic_regression
    COMMAND semantic_test
)

add_executable(backend_test
    tests/backend_test.cpp
)

target_link_libraries(backend_test PRIVATE lovec1_codegen)

add_test(
    NAME backend_regression
    COMMAND backend_test
)

find_program(CLANG_EXECUTABLE NAMES clang REQUIRED)

add_test(
    NAME backend_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/backend_runtime.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/backend_runtime.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/backend_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/backend_runtime_test.cmake
)

add_test(
    NAME loop_control_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/loop_control.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/loop_control_test.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/loop_control_test
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/loop_control_test.cmake
)

add_test(
    NAME invalid_break_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_break.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/invalid_break.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_loop_control_test.cmake
)

add_test(
    NAME invalid_continue_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_continue.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/invalid_continue.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_loop_control_test.cmake
)


# ==================================================
# LOVE_READ INPUT TESTS
# ==================================================

add_test(
    NAME input_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/input_runtime.lc
        -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/input_runtime.txt
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/input_runtime.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/input_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/input_runtime_test.cmake
)

add_test(
    NAME invalid_input_undefined_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_undefined.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/invalid_input_undefined.ll
        -DEXPECTED_MESSAGE=love_read
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_test.cmake
)

add_test(
    NAME invalid_input_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_type.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/invalid_input_type.ll
        -DEXPECTED_MESSAGE=love_read
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_test.cmake
)

add_test(
    NAME invalid_input_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_runtime.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/invalid_input_runtime.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/invalid_input_runtime
        -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_runtime.txt
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/invalid_input_runtime_test.cmake
)


# ==================================================

add_test(
    NAME multi_input_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/multi_input.lc
        -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/multi_input.txt
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/multi_input
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/multi_input_test.cmake
)


add_test(
    NAME guess_game_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/examples/guess_game.lc
        -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/tests/guess_game.txt
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/guess_game
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/guess_game_test.cmake
)

# FUNCTION RUNTIME TESTS
# ==================================================

add_test(
    NAME function_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_runtime.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_runtime.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_runtime_test.cmake
)

# ==================================================
# FUNCTION ERROR-HANDLING TESTS
# ==================================================

add_test(
    NAME function_wrong_arg_count_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_wrong_arg_count.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_wrong_arg_count.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME function_wrong_arg_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_wrong_arg_type.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_wrong_arg_type.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME function_undefined_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_undefined.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_undefined.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME function_wrong_return_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_wrong_return_type.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_wrong_return_type.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

# ==================================================
# FUNCTION SCOPE AND PARAMETER ISOLATION TESTS
# ==================================================

add_test(
    NAME function_same_local_names_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_same_local_names.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_same_local_names.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_same_local_names
        "-DEXPECTED_OUTPUT=100\n200\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_parameter_isolation_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_parameter_isolation.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_parameter_isolation.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_parameter_isolation
        "-DEXPECTED_OUTPUT=10\n15\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_recursive_scope_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_recursive_scope.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_recursive_scope.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_recursive_scope
        "-DEXPECTED_OUTPUT=15\n16\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_scope_leak_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_leak.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_scope_leak.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

# ==================================================
# FUNCTION RETURN BEHAVIOR TESTS
# ==================================================

add_test(
    NAME function_nested_return_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_nested_return.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_nested_return.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_nested_return
        "-DEXPECTED_OUTPUT=2\n1\n0\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_loop_return_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_loop_return.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_loop_return.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_loop_return
        "-DEXPECTED_OUTPUT=3\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_after_return_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_after_return.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_after_return.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_after_return
        "-DEXPECTED_OUTPUT=42\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_missing_return_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_missing_return.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_missing_return.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

# ==================================================
# FUNCTION EDGE-CASE TESTS
# ==================================================

add_test(
    NAME function_forward_call_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_forward_call.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_forward_call.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_forward_call
        "-DEXPECTED_OUTPUT=42\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_mutual_recursion_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_mutual_recursion.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_mutual_recursion.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_mutual_recursion
        "-DEXPECTED_OUTPUT=1\n1\n0\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_multiple_returns_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_multiple_returns.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_multiple_returns.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_multiple_returns
        "-DEXPECTED_OUTPUT=1\n0\n-1\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

add_test(
    NAME function_nested_string_calls_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_nested_string_calls.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_nested_string_calls.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/function_nested_string_calls
        "-DEXPECTED_OUTPUT=[Hello, LoveC]\n"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_scope_runtime_test.cmake
)

# ==================================================
# CLI REGRESSION TESTS
# ==================================================

add_test(
    NAME cli_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.lc
        -DWORKDIR=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.cmake
)


# ==================================================
# RANDOM BUILT-IN REGRESSION TESTS
# ==================================================

add_test(
    NAME random_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_runtime.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_runtime.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/random_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/random_runtime_test.cmake
)

add_test(
    NAME random_wrong_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_wrong_type.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_wrong_type.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME random_wrong_count_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_wrong_count.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_wrong_count.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME random_reserved_name_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_reserved_name.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_reserved_name.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)

add_test(
    NAME random_reversed_range_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_reversed_range.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_reversed_range.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/random_reversed_range
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/random_invalid_range_test.cmake
)


# ==================================================
# RANDOM QUALITY REGRESSION TEST
# ==================================================

add_test(
    NAME random_quality_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DCLANG=${CLANG_EXECUTABLE}
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/random_quality_smoke.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/random_quality_smoke.ll
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/random_quality_smoke
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/random_quality_test.cmake
)


# ==================================================
# LOVEC 0.7.0 INTEGER ARRAY REGRESSION TESTS
# ==================================================

add_test(
    NAME array_basic_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_basic.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_basic_test
        "-DEXPECTED_OUTPUT=90\n95\n85\n100\n3\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_continue_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_continue.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_continue_test
        "-DEXPECTED_OUTPUT=10\n30\n40\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_break_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_break.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_break_test
        "-DEXPECTED_OUTPUT=10\n20\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_nested_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_nested.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_nested_test
        "-DEXPECTED_OUTPUT=1\n2\n3\n2\n4\n6\n3\n6\n9\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_bounds_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_bounds.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_bounds_test
        -DEXPECT_MODE=runtime_failure
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_negative_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_negative.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_negative_test
        -DEXPECT_MODE=runtime_failure
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_mixed_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_mixed.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_mixed_test
        -DEXPECT_MODE=compile_failure
        -DEXPECTED_MESSAGE=same type
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_empty_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_empty.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_empty_test
        -DEXPECT_MODE=compile_failure
        -DEXPECTED_MESSAGE=Empty
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)


add_test(
    NAME array_invalid_index_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_invalid_index.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_invalid_index_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Array index must be int"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_loop_scope_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_loop_scope.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_loop_scope_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Undefined variable"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME function_call_main_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/function_call_main.lc
        -DIR=${CMAKE_CURRENT_BINARY_DIR}/function_call_main.ll
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/function_error_test.cmake
)


# ==================================================
# LOVEC 0.8.0 TYPED ARRAY REGRESSION TESTS
# ==================================================

add_test(
    NAME array_float_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_float.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_float_test
        "-DEXPECTED_OUTPUT=1.5\n3.5\n2.5\n2\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_bool_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_bool.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_bool_test
        "-DEXPECTED_OUTPUT=1\n1\n1\n2\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_string_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_string.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_string_test
        "-DEXPECTED_OUTPUT=red\ngreen\nblue\n2\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_typed_empty_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_typed_empty.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_typed_empty_test
        "-DEXPECTED_OUTPUT=0\n0\n0\n0\n"
        -DEXPECT_MODE=runtime_success
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)


# ==================================================
# LOVEC 0.8.0 ARRAY TYPE-SAFETY REGRESSION TESTS
# ==================================================

add_test(
    NAME array_invalid_int_assignment_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_invalid_int_assignment.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_invalid_int_assignment_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Array element assignment expects int"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_invalid_float_assignment_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_invalid_float_assignment.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_invalid_float_assignment_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Array element assignment expects float"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_invalid_float_initializer_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_invalid_float_initializer.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_invalid_float_initializer_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=array<float>"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_unsupported_type_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_unsupported_type.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_unsupported_type_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=array<char>"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME array_untyped_empty_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_untyped_empty.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_untyped_empty_test
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Empty arrays"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)


# ==================================================
# TYPED ARRAY REASSIGNMENT TESTS - LoveC 0.9.0
add_test(
    NAME typed_array_empty_reassignment_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_empty_reassignment.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_empty_reassignment
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_empty_reassignment_test.cmake
)

add_test(
    NAME typed_array_wrong_reassignment_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_wrong_reassignment.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_wrong_reassignment
        -DEXPECT_MODE=compile_failure
        "-DEXPECTED_MESSAGE=Type mismatch"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)


# TYPED ARRAY FUNCTION TESTS - LoveC 0.9.0
# ==================================================
add_test(
    NAME typed_array_function_return_expressions_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_return_expressions.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_return_expressions
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_return_expressions_test.cmake
)

add_test(
    NAME typed_array_function_nested_empty_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_nested_empty.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_nested_empty
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_nested_empty_test.cmake
)


add_test(
    NAME typed_array_function_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_runtime.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_runtime_test.cmake
)

add_test(
    NAME typed_array_function_empty_runtime_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_empty_runtime.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_empty_runtime
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_empty_runtime_test.cmake
)

add_test(
    NAME typed_array_function_wrong_argument_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_wrong_argument.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_wrong_argument
        -DEXPECT_MODE=compile_failure
        -DEXPECTED_MESSAGE=expects
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME typed_array_function_wrong_return_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_function_wrong_return.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_function_wrong_return
        -DEXPECT_MODE=compile_failure
        -DEXPECTED_MESSAGE=Return
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

add_test(
    NAME typed_array_nested_rejected_regression
    COMMAND ${CMAKE_COMMAND}
        -DLOVEC=$<TARGET_FILE:lovec1>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/array_nested_rejected.lc
        -DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/array_nested_rejected
        -DEXPECT_MODE=compile_failure
        -DEXPECTED_MESSAGE=scalar
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/array_runtime_test.cmake
)

endif() # NOT CMAKE_CROSSCOMPILING
