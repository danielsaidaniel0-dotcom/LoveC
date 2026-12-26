# LoveC Language Reference

**Version:** 1.0.0
**Compiler:** LoveC Native Compiler (LLVM)

This document describes the language supported by `compiler/lovec1`.

## 1. Hello, LoveC!

    love_fn main() -> int
        love_say "Hello, LoveC!"
        love_return 0
    end

## 2. Comments

LoveC supports `#` and `//` line comments.

## 3. Variables

Type inference:

    age := 15
    name := "Mahiru"

Explicit types:

    age: int := 15
    name: string := "Mahiru"
    score: float := 95.5
    active: bool := true

Assignment:

    age = 16

## 4. Data types

Supported scalar types:

- `int`
- `float`
- `bool`
- `string`

## 5. Output and input

Use `love_say` to print values:

    love_say "Hello, LoveC!"
    love_say 123

Use `love_read` to read into a declared variable:

    age: int := 0
    love_read age

Input supports `int`, `float`, and `string`.

## 6. Conditions

Conditions begin with `?`. Use `otherwise` for the alternative branch.

    ? age >= 18
        love_say "Adult"
    otherwise
        love_say "Under 18"
    end

Conditions can be nested.

## 7. Loops

While loop:

    count := 1
    love_while count <= 5
        love_say count
        count = count + 1
    end

For-each loop:

    numbers := [10, 20, 30]
    love_for number in numbers
        love_say number
    end

Loop control:

- `love_break` exits the current loop.
- `love_continue` skips to the next iteration.

Both statements must appear inside a loop.

## 8. Functions

Functions use typed parameters and explicit return types:

    love_fn add(a: int, b: int) -> int
        love_return a + b
    end

    love_fn main() -> int
        result := add(10, 20)
        love_say result
        love_return 0
    end

The compiler supports recursive calls, forward calls, and functions that
accept or return typed arrays.

## 9. Arrays

Array literals:

    integers := [10, 20, 30]
    decimals := [1.5, 2.5, 3.5]
    names := ["A", "B", "C"]
    flags := [true, false, true]

Explicit array types:

    numbers: array<int> := [1, 2, 3]

Empty arrays require an explicit type:

    numbers: array<int> := []

Indexing and assignment:

    first := numbers[0]
    numbers[1] = 99

Array indexes start at zero. Runtime bounds checks are performed.
Arrays can be reassigned when their types match. Nested arrays are not
supported.

## 10. Operators

Arithmetic:

- `+` addition and string concatenation
- `-` subtraction
- `*` multiplication
- `/` division
- `%` modulo

Comparison:

- `==` equal
- `!=` not equal
- `<` less than
- `<=` less than or equal
- `>` greater than
- `>=` greater than or equal

Logical:

- `&&` logical AND
- `||` logical OR
- `!` logical NOT

Logical AND and OR use short-circuit evaluation.

## 11. Built-in functions

`love_count(array)` returns the number of elements in an array as an integer.

    numbers := [10, 20, 30]
    count := love_count(numbers)
    love_say count

`love_random(min, max)` returns a random integer in the inclusive range.
Both arguments must be integers, and the minimum cannot exceed the maximum.

    number := love_random(1, 100)
    love_say number

The current random-number runtime uses Linux `getrandom`.

## 12. Strings

Supported escape sequences:

- `\n` newline
- `\t` tab
- `\r` carriage return
- `\"` double quote
- `\\` backslash

Strings can be concatenated with `+`:

    name := "LoveC"
    message := "Hello, " + name
    love_say message

## 13. Modules

Use `love_use` to import another source module:

    love_use math_utils

The compiler resolves `math_utils.lc` relative to the importing source
file's directory.

Import statements must appear at the top level, not inside functions or
other nested scopes. Imported modules cannot define their own `main`
function. Modules may import other modules, including shared dependencies.

## 14. Compiler usage

Build from the repository root:

    cmake -S compiler/lovec1 -B compiler/lovec1/build
    cmake --build compiler/lovec1/build -j2

Compile a source file:

    compiler/lovec1/build/lovec1 program.lc

Display help or version:

    compiler/lovec1/build/lovec1 --help
    compiler/lovec1/build/lovec1 --version

Generate LLVM IR:

    compiler/lovec1/build/lovec1 program.lc --emit-llvm output.ll

Generate a native executable:

    compiler/lovec1/build/lovec1 program.lc -o program

Native executable generation requires Clang.

## 15. Runtime notes and limitations

- Arrays contain elements of one supported scalar type.
- Nested arrays are not supported.
- Empty arrays require explicit array types.
- Array and string allocations are managed for the program lifetime and
  cleaned up when the program exits normally through `main`.
- This release does not provide garbage collection.
- `love_random` currently requires Linux `getrandom`.

---

**LoveC 1.0.0 — Native Compiler Language Reference**
