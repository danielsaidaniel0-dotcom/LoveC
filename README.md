# LoveC

<p align="center">
  <img src="assets/lovec-logo.png" alt="LoveC Logo" width="220">
</p>


An independent programming language and native compiler.

**Version 1.0.0**

**Created by Sai Aung Ye Thway**

## Download LoveC 1.0.0

Get the official native compiler for your platform:

- **Linux x86-64:** [Download LoveC for Linux](https://github.com/danielsaidaniel0-dotcom/LoveC/releases/download/v1.0.0/LoveC-1.0.0-linux-x86_64.tar.gz)
- **Windows x86-64:** [Download LoveC for Windows](https://github.com/danielsaidaniel0-dotcom/LoveC/releases/download/v1.0.0/lovec-1.0.0-windows-x86_64.zip)
- **Checksums:** [Download SHA256SUMS](https://github.com/danielsaidaniel0-dotcom/LoveC/releases/download/v1.0.0/SHA256SUMS)

See the [full release notes](https://github.com/danielsaidaniel0-dotcom/LoveC/releases/tag/v1.0.0).

## Operating System Support

| Operating System | Architecture | Status |
|---|---|---|
| Linux (Fedora tested) | x86-64 | Tested |
| Windows | x86-64 | Cross-compiled; runtime validation outstanding |
| macOS | — | Runtime validation outstanding |

## About

LoveC is an independent programming language with a native compiler
built using LLVM.

## Features

- Native code generation through LLVM
- Typed variables and expressions
- Functions with typed parameters and return types
- Typed arrays and array-returning functions
- Control flow, conditions, and loops
- Semantic type checking
- Runtime memory management
- Source modules
- Built-in input, output, and utility functions

## Editor Support

LoveC provides editor integration for the following editors:

| Editor | Language Support |
|---|---|
| [Visual Studio Code](https://code.visualstudio.com/) | Supported |
| [VSCodium](https://vscodium.com/) | Supported |
| [Neovim](https://neovim.io/) | Supported |

### Editor Features

The LoveC editor integrations provide:

- LoveC syntax highlighting
- Code completion
- Real-time diagnostics
- Hover information
- Go to Definition
- Code formatting

VS Code and VSCodium also provide a Compile and Run command.

Neovim users can compile and run LoveC programs using the LoveC compiler.

**Note:** The LoveC compiler must be installed separately. Editor support
does not replace the compiler.

## Install LoveC

For prebuilt Linux x86_64 installation, see
[Linux Installation](docs/INSTALL.md).

## Requirements for running LoveC

- Linux x86_64
- Clang is required to generate native executables.
- A compatible C/C++ runtime and system libraries.

The supplied Linux package has been tested on Fedora 45.
Other distributions have not yet been verified.

## Build from source

Building the compiler yourself requires:

- C++17 compiler
- CMake 3.20 or newer
- LLVM development libraries
- Clang

```bash
cmake -S compiler/lovec1 -B compiler/lovec1/build
cmake --build compiler/lovec1/build -j2
```

## Run tests

```bash
ctest --test-dir compiler/lovec1/build --output-on-failure
```

## LoveC Learning

- [LoveC Language Reference](docs/LANGUAGE.md)

## Support & Contact

Need help with LoveC, found a bug, or have a question?

- **Bug reports:** Open an issue on the LoveC GitHub repository.
- **Questions & support:** Contact us at [danielsaidaniel@gmail.com](mailto:danielsaidaniel@gmail.com).

We appreciate your feedback and contributions!

## License

LoveC is licensed under the MIT License.

Copyright (c) 2026 LoveC Project.
