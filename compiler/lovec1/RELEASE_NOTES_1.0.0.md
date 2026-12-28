# LoveC Native Compiler 1.0.0

LoveC 1.0.0 marks the completion of the original native compiler development
roadmap and the first stable release of the LoveC native compiler.

## Language features

- Variables with inferred or explicit types.
- Integer, floating-point, boolean, and string values.
- Arithmetic, comparison, and logical operators.
- String concatenation and escape sequences.
- Conditional statements with `?` and `otherwise`.
- `love_while` and `love_for` loops.
- `love_break` and `love_continue`.
- User-defined functions with typed parameters and return values.
- Recursion, mutual recursion, forward calls, and nested function calls.
- Homogeneous arrays of integers, floats, booleans, and strings.
- Typed array parameters and return values.
- Array indexing, assignment, iteration, and bounds checking.
- `love_say` output and `love_read` input.
- `love_count` and `love_random` built-in functions.
- `#` and `//` line comments.

## Module system

- Import source modules with `love_use`.
- Resolve module paths relative to the importing source file.
- Support nested module dependencies and shared dependencies.
- Prevent repeated module loading.
- Detect missing modules and circular imports.
- Reject imported modules that define `main`.
- Require imports at the top level.

## Compiler and runtime

- Native compiler implemented in C++ with an LLVM-based backend.
- Command-line support for help, version reporting, output paths, and LLVM IR.
- Runtime checks for invalid input, array bounds, allocation failures,
  and invalid random ranges.
- Runtime allocation cleanup on normal program exit and invalid-input exit.

## Verification

The release candidate's CTest suite contains 67 tests, covering the lexer,
parser, semantic analysis, backend, runtime, language features, and command
line behavior. Module import scenarios are included in the CLI regression
tests.

## Known limitations

- Nested arrays are not supported.
- Empty arrays require an explicit array type.
- Arrays and strings are retained for the program lifetime and cleaned up
  when the program exits through the supported runtime cleanup paths.
- The runtime does not provide garbage collection.
- `love_random` uses platform-specific system random-number APIs:
  macOS `arc4random_buf`, Windows `BCryptGenRandom`, and Linux `getrandom`.
  Runtime validation is currently confirmed on Linux.

## License

LoveC is distributed under the MIT License. See the `LICENSE` file.
