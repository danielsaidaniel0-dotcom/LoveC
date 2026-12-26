<p align="center">
  <img src="assets/lovec-logo.webp" alt="LoveC Logo" width="220">
</p>

# LoveC

### An independent programming language and native compiler

**Version 0.9.0**

---

## About

LoveC is an independent programming language project focused on
building a native compiler with LLVM.

## Features

- Native LLVM-based compiler
- Typed variables and expressions
- Functions with typed parameters and return types
- Typed arrays and array reassignment
- Array-returning function calls
- Control flow and loops
- Semantic type checking
- Runtime memory management

## Requirements

- C++17 compiler
- CMake 3.20 or newer
- LLVM development libraries

## Build

```bash
cmake -S compiler/lovec1 -B compiler/lovec1/build
cmake --build compiler/lovec1/build -j2
```

## Tests

```bash
ctest --test-dir compiler/lovec1/build --output-on-failure
```

## Documentation

- [LoveC Language Reference](docs/LANGUAGE.md)

## License

LoveC is licensed under the [MIT License](LICENSE).

Copyright (c) 2026 LoveC Project.
