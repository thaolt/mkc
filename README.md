# mkc

**Make with C.**

The simplicity of Make. The flexibility of C.

mkc is a lightweight build system that uses C as its build language. Targets, prerequisites, recipes, and pattern rules follow GNU Make concepts, but the build description is an ordinary C program, `mkc.cmd`, that links against a single generated header, `mkc.h`.

> **Project status:** the rewrite is in progress. The core engine (rules, pattern rules, automatic variables, dependency tracking, `-j` parallel jobs, dry run, always-make) is implemented on POSIX and Windows. See [Limitations](#limitations).

## Layout

```text
mkc.cmd              Polyglot (POSIX sh, Windows batch, C): amalgamator at the root,
                     build script in downstream projects
mkc.h                Generated single-header library (committed)
src/                 Library sources, split by responsibility
  public.h           Public API (macros and prototypes)
  internal.h         Private types and shared helpers
  platform.h         OS interface (file info, spawn, wait, directories)
  platform_posix.c   POSIX implementation (fork/exec, waitpid, stat)
  platform_win32.c   Windows implementation (CreateProcess, GetFileAttributesEx)
  util.c             Allocation, strings, lists, hashing
  vars.c             NAME=value variables and $-expansion
  rule.c             Rule, phony, pattern, and default registration
  graph.c            Target resolution, pattern instantiation, cycle detection
  build.c            Dirty checks and the parallel scheduler
  state.c            .mkc/ fingerprints for file targets
  self.c             Rebuilds mkc when mkc.cmd is newer (POSIX)
  cli.c              mkc_init, mkc_run, command-line parsing
tests/               Unit tests, integration project, and runners
examples/hello/      Minimal example
```

## Getting started

Build the amalgamated header from the sources (run from the repository root):

```sh
./mkc.cmd           # POSIX: writes mkc.h
mkc.cmd             # Windows: writes mkc.h
```

A downstream project keeps its build script in one `mkc.cmd` file (see `examples/hello/mkc.cmd`). The same file is valid POSIX sh, a Windows batch file, and C. The sh or batch part compiles the C part against `mkc.h` and runs it:

```sh
cd examples/hello
MKC_INCLUDE=../.. ./mkc.cmd      # first build: compiles ./mkc
./mkc                            # builds the default target
./mkc run
```

On Windows, run the same file from `cmd` (the binary is `mkc.exe`):

```bat
set MKC_INCLUDE=..\..
mkc.cmd run
```

On Windows the batch part compiles the C part with the first available compiler (`cl`, then `clang`, then `gcc`) and rebuilds only when `mkc.cmd` is newer than `mkc.exe`.

Because the file is also a shell script, it must be executable on POSIX (`chmod +x mkc.cmd`).

## Example build script

```c
#define MKC_IMPLEMENTATION
#include <mkc.h>

int main(int argc, char **argv)
{
    mkc_init(argc, argv);

    const char *cc = mkc_var("CC", "cc");

    mkc_pattern("%.o", MKC_DEPS("%.c"), MKC_CMD(cc, "-c", "$<", "-o", "$@"));
    mkc_rule("app", MKC_DEPS("src1.o", "src2.o"), MKC_CMD(cc, "$^", "-o", "$@"));
    mkc_phony("all", MKC_DEPS("app"), MKC_NOP);
    mkc_phony("run", MKC_DEPS("app"), MKC_CMD("./app"));
    mkc_phony("clean", NULL, MKC_RM("app", "src1.o", "src2.o"));
    mkc_default("all");

    return mkc_run();
}
```

## Make concepts in mkc

| GNU Make                          | mkc                                             |
|-----------------------------------|-------------------------------------------------|
| `target: prereqs` + recipe        | `mkc_rule("target", MKC_DEPS("prereqs"), MKC_CMD(...))` |
| `.PHONY` target                   | `mkc_phony(...)`                                |
| Phony with no recipe (alias)      | `mkc_phony("all", MKC_DEPS(...), MKC_NOP)`      |
| `%.o: %.c` pattern rule           | `mkc_pattern("%.o", MKC_DEPS("%.c"), ...)`      |
| `$@ $< $^ $* $$`                  | same, expanded per argument                     |
| `NAME ?= value`                   | `mkc_var("NAME", "value")`                      |
| `.DEFAULT_GOAL`                   | `mkc_default("name")`                           |
| `rm -f file` recipe               | `MKC_RM("file")`                                |
| `$(SHELL) -c "..."`               | `MKC_SH("...")` (`/bin/sh -c` or `cmd /c`)      |

Recipes are argument vectors, not shell strings. Use `MKC_SH` when you need shell syntax.

`mkc_var` precedence: command-line `NAME=value`, then the environment, then the fallback.

## Command line

```text
mkc [options] [target ...] [NAME=value ...]

  -h, --help          Show help
  -V, --version       Show version
  -n, --dry-run       Print commands without executing them
  -B, --always-make   Rebuild all targets
  -C DIR              Change to DIR before doing anything
  -j N, --jobs N      Run up to N recipes in parallel (1-64)
  --list              List registered targets
```

## Build behaviour

- A file target is rebuilt when it is missing, when a prerequisite is newer, when a prerequisite was rebuilt, or when its recipe changed since the last build (fingerprints live in `.mkc/`).
- Phony targets with recipes always run. Phony targets without recipes change when any prerequisite changes.
- Pattern rules are used when no explicit rule matches. A pattern applies only when all of its prerequisites can be found or built.
- Within a single target, recipes run in order. Across targets, `-j` starts every ready target up to the job limit.

## Platform support

| Platform            | Status                                                             |
|---------------------|--------------------------------------------------------------------|
| Linux (gcc, tcc)    | Tested: unit tests and integration suite pass                      |
| macOS / BSD (clang) | Written for POSIX; not yet tested                                  |
| Windows (cl, clang, gcc via `mkc.cmd`) | Written; not yet tested on Windows                |

## Limitations

- **Output with `-j`:** parallel jobs share stdout and stderr, so lines from different recipes can interleave.
- **Windows process model:** recipes run through `CreateProcess` with inherited handles, and POSIX uses `fork`/`execvp`. No third-party runtime dependencies are used.
- **Not implemented:** `-f FILE`, `$(shell)`, conditionals, `include`, header-dependency tracking, and Make's text parser. mkc does not read Makefiles.

## Verification

```sh
./tests/run.sh   # POSIX: unit tests plus integration suite (uses $CC, default cc)
tests\run.bat    # Windows: unit tests (requires cl)
```

## Design boundaries

mkc is not a package manager, compiler driver, or Makefile parser. It is a small build engine with a C API. Ordinary builds stay short, and C handles the rest when a project needs more than rules.

**No DSL. No VM. Just C.**
