# mkc

**Make with C.**

The simplicity of Make. The flexibility of C.

mkc is a lightweight, general-purpose build system that uses C as its build language. Instead of learning another configuration language or installing a dedicated build tool, you write your build logic in an ordinary C source file called `mk.c`.

The goal is simple: **one script, one header, one command.**

> **Project status:** mkc is in early development. The bootstrap, minimal CLI and automatic self-rebuilding are implemented. The target-based build engine is still under development.

## Why mkc?

GNU Make is small, useful and remarkably flexible. However, complex build logic often requires learning a mixture of Makefile syntax, variable expansion, shell scripting and platform-specific conventions.

mkc keeps the familiar concepts of targets, dependencies and recipes, but replaces the custom build language with C.

- **Minimal dependencies:** a POSIX shell, a C compiler and standard Unix utilities.
- **Single-header distribution:** the build engine lives in `mkc.h`.
- **No dedicated installation:** each project bootstraps its own native `mkc` executable.
- **Compiler-agnostic:** prefer TinyCC when available; fall back to the system C compiler. GCC and Clang can also be selected explicitly.
- **Language-agnostic:** intended to build software in C, C++, Odin, V, Rust, Go or any other language with a command-line toolchain.
- **Self-rebuilding:** changing `mk.c` triggers recompilation before the next build.
- **No JIT requirement:** ordinary native executables avoid the executable-heap restrictions that can affect in-memory compilation.

## How it works

A project contains a self-contained Shell/C hybrid script named `mk.c`. The shell section prepares dependencies and compiles the C section into a native executable named `mkc` in the current working directory.

```text
mk.c
  |
  +-- Shell bootstrap: resolve mkc.h and select a host compiler
  |
  +-- C compiler: compile the build script
  |
  +-- mkc: native, self-rebuilding build executable
```

The shell bootstrap is enclosed in `#if 0` and `#endif`, so the C preprocessor ignores it. The shebang is removed before compilation. Once compiled, the build executable can run without invoking the bootstrap unless its source has changed.

For distribution, the bootstrap can download a versioned `mkc.h` and cache it in:

```text
$HOME/.cache/mkc/<version>/mkc.h
```

Projects can share a cached version or select different versions independently. A cached header does not require another download for subsequent builds. The remote release URL must be configured before this mode can be used.

## Getting started

With `mk.c` and `mkc.h` available (or a configured remote-header bootstrap), run the prototype from your project directory:

```sh
chmod +x mk.c
./mk.c -h
```

This creates and runs `./mkc`. After the first bootstrap, use:

```sh
./mkc -h
./mkc --version
```

To select the host compiler explicitly:

```sh
MKC_CC=gcc ./mk.c
MKC_CC=clang ./mk.c
MKC_CC=tcc ./mk.c
```

The default bootstrap prefers the installed `tcc` executable, otherwise using `cc`. It relies on ahead-of-time compilation rather than `tcc -run`, and does not require changing the system's security policy.

The versioned-download bootstrap also supports cached-only operation:

```sh
MKC_OFFLINE=1 ./mk.c
```

### Minimal C API (available today)

The C portion of a build script currently looks like this:

```c
#define MKC_IMPLEMENTATION
#include <mkc.h>

int main(int argc, char **argv)
{
    mkc_init(argc, argv);
    return mkc_run();
}
```

The prototype has a private build context, `-h` / `--help`, and `-V` / `--version`. With no arguments, it currently returns successfully without executing build targets.

### Automatic self-rebuilding

Edit `mk.c`, then run `./mkc` again:

```sh
touch mk.c
./mkc -h
```

```text
mkc: mk.c changed; rebuilding...
mkc 0.1.0 - Make with C.
```

At initialization, mkc checks whether `mk.c` is newer than the generated executable. If it is, mkc hands control back to the shell bootstrap, which recompiles the script, atomically replaces the old executable and forwards the original command-line arguments.

A failed compilation leaves the previous executable intact and does not execute stale build logic. The initial implementation expects `./mk.c` and `./mkc` in the project root and tracks changes to `mk.c`; tracking build-script headers is planned.

## Requirements and portability

The initial implementation targets POSIX systems and has been tested with GCC on Linux. Compatibility with TinyCC, Clang, macOS and BSD is intended but still requires validation; native Windows support is a future goal.

The bootstrap needs `/bin/sh`, a compatible host C compiler and standard command-line utilities. `curl` is only needed when downloading an uncached header. The build engine should not require Make, CMake, Ninja, Python, Node.js or an external runtime.

## Design boundaries

mkc is not intended to be a package manager, compiler, toolchain manager, Makefile parser or large cross-platform project generator. It is a general-purpose build engine with a small C API.

The aim is to keep ordinary builds simple and let C handle the complexity when a project genuinely needs it.

**No DSL. No VM. Just C.**
