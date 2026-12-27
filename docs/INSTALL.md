# Installing LoveC 1.0.0 on Linux

This guide covers the prebuilt Linux x86_64 package.

## 1. Requirements

- Linux x86_64
- Clang for generating native executables

The compiler package does not require users to install LLVM development
libraries or CMake.

## 2. Extract the package

Download the LoveC Linux archive and open a terminal in its download
directory.

```bash
tar -xzf LoveC-1.0.0-linux-x86_64.tar.gz
cd LoveC-1.0.0-linux-x86_64
```

The extracted directory contains:

- `bin/` — LoveC compiler
- `docs/` — documentation
- `examples/` — example programs
- `install.sh` — installer
- `uninstall.sh` — uninstaller

## 3. Install

Run:

```bash
bash install.sh
```

The installer places LoveC under:

```text
~/.local/lib/lovec/1.0.0/
```

It creates the command:

```text
~/.local/bin/lovec
```

The installer adds `~/.local/bin` to `.bashrc` and `.zshrc`
when the LoveC PATH entry is not already present.

Open a new terminal after installation.

## 4. Verify installation

```bash
lovec --version
lovec --help
```

The version command should report:

```text
LoveC Compiler 1.0.0
```

## 5. Write your first program

Create a file named `hello.lc`:

```lovec
love_fn main() -> int
    love_say "Hello from LoveC!"
    love_return 0
end
```

## 6. Compile and run

```bash
lovec hello.lc -o hello
./hello
```

Expected output:

```text
Hello from LoveC!
```

Native executable generation requires Clang to be available in PATH.

## 7. Uninstall

Return to the extracted package directory and run:

```bash
bash uninstall.sh
```

The uninstaller removes the marked LoveC 1.0.0 installation and its
LoveC launcher. It does not remove the PATH entry from shell
configuration files.

## Notes

- This archive targets Linux x86_64.
- Fedora 45 is the currently tested distribution.
- Compatibility with other distributions has not yet been verified.
- The current `love_random` runtime uses Linux `getrandom`.
- The compiler currently generates a native executable with `-o`.
