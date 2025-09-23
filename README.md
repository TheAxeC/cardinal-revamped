# Cardinal: A Small, Fast, Class-Based Concurrent Scripting Language

<p align="center">
<img src="logo.png" alt="Cardinal Logo" width="500"/>
</p>

## Background

Cardinal is a lightweight concurrent scripting language inspired by Wren, with roots in Smalltalk, Lua, and Erlang. It is a C++ rewrite aimed at clarity for education and research while preserving Wren's goals: minimalism, speed, and expressive object-oriented design. Cardinal is intended for embedding and compiles as C++20 with no external dependencies. A single header amalgamation is also available for rapid prototyping.

```dart
System.print("Hello, world!")

class Cardinal {
  flyTo(city) {
    System.print("Flying to %(city)")
  }
}

var adjectives = Fiber.new {
  ["small", "clean", "fast"].each {|word| Fiber.yield(word) }
}

while (!adjectives.isDone) System.print(adjectives.call())
```

## Design Goals

* Small and readable
  VM and runtime are compact and heavily commented for approachability.

* Fast and efficient
  Single-pass compiler to tight bytecode and a compact object representation.

* Class-based
  Classes are first-class and form the core abstraction.

* Concurrency by design
  Lightweight fibers enable coroutine-style concurrency.

* Embeddable and portable
  No external deps, minimal stdlib, clean C++20 build, and a simple C++ API.

* Header-only option
  Single-header distribution for experiments. Expect slightly longer compiles and about 15 percent slower foreign method calls compared to the library build.

## Educational Use

* Readable C++ codebase for courses on PL, VMs, and concurrency
* Suitable for labs and capstone projects focused on language design
* Clean separation of concerns that maps to standard PL curricula

## Research Applications

* Master thesis projects on type systems, effect handlers, memory models, GC strategies, and concurrency paradigms
* Rapid prototyping of runtime and language features due to higher level C++
* Small footprint that supports fast iteration

---

## Build and Run

You can build with either the helper Python script (recommended) or raw CMake. A legacy Premake flow is also provided.

### Prerequisites

* C++20 compiler

  * Linux: GCC 11+ or Clang 13+
  * macOS: Xcode 14+ or Homebrew clang
  * Windows: MSVC 19.3x in Visual Studio 2022
* CMake 3.20 or newer
* Python 3.8+ to use `utils/build.py`
* Optional: Premake5 for the legacy flow

Project layout highlights:

```bash
src/                  Core implementation
src/include/          Public headers (cardinal.hpp, wren.h, etc.)
src/test-cardinal/    Cardinal test app sources
src/test-wren/        Wren test app sources
utils/build.py        Unified builder and runner
utils/scripts/        Benchmarks, tests, codegen tools
utils/build/cmake/    CMake project root
bin/                  Built executables (by config suffix)
build/                CMake or Premake build trees
```

### Quick start using the helper script

Default configuration is `dist` which maps to `CMAKE_BUILD_TYPE=Dist`.

```bash
# From the repository root
python3 utils/build.py --build
```

Build a specific target:

```bash
python3 utils/build.py --build --target cardinal
python3 utils/build.py --build --target cardinal_test
python3 utils/build.py --build --target wren
python3 utils/build.py --build --target wren_test
```

Run a built tool:

```bash
# Runs from bin/, passing any arguments after the name
python3 utils/build.py --run cardinal_test
python3 utils/build.py --run cardinal_test -- some_arg
```

Select a configuration:

```bash
# debug, release, or dist (default)
python3 utils/build.py --build --config debug
python3 utils/build.py --build --config release
python3 utils/build.py --build --config dist
```

Clean artifacts:

```bash
python3 utils/build.py --clean
```

Run tests and benchmarks:

```bash
python3 utils/build.py --test
python3 utils/build.py --benchmark
python3 utils/build.py --benchmark --html   # write an HTML report
python3 utils/build.py --baseline           # generate a benchmark baseline
python3 utils/build.py --benchmark --graph  # display results as a graph
```

Utilities:

```bash
# Convert a .crd standard library file to a C string header
python3 utils/build.py --convert src/cardinal/core/core_source.crd src/cardinal/core/core_source.inc

# Generate a single-header amalgamation
python3 utils/build.py --amalgamation                 # default output path
python3 utils/build.py --amalgamation out.hpp         # choose output path

# Code metrics and TODOs
python3 utils/build.py --cloc
python3 utils/build.py --todo
```

Executable names and locations:

* `bin/cardinal_test` for Dist
* `bin/cardinal_test-r` for Release
* `bin/cardinal_test-d` for Debug
* Same scheme for `wren_test`
* On Windows the suffix is the same and an `.exe` extension is added

### Raw CMake (without the helper script)

The CMake project root is `utils/build/cmake`.

```bash
# Dist
cmake -S utils/build/cmake -B build/dist -DCMAKE_BUILD_TYPE=Dist
cmake --build build/dist -j

# Release
cmake -S utils/build/cmake -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j

# Debug
cmake -S utils/build/cmake -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j
```

Build specific targets:

```bash
cmake --build build/dist --target cardinal
cmake --build build/dist --target cardinal_test
```

Binaries are configured to be written to `bin/` with the config suffix rules shown above.

### Legacy build system: Premake + Make or IDE projects

Premake is optional and provided for platform specific project generation.

```bash
# Generate makefiles with gmake2 and build
python3 utils/build.py --use-premake --premake --action gmake2
python3 utils/build.py --use-premake --make all

# Other actions: vs2019, xcode4, codeblocks, codelite, gmake2-cpp20, etc.
python3 utils/build.py --use-premake --premake --action vs2019
```

Targets for the legacy flow:

* `cardinal` and `wren` static libraries
* `cardinal_test` and `wren_test` console apps
* `all` meta target

---

## Embedding Basics

* Create a VM, load modules, and bind foreign classes or methods through the C++ API in `src/include/cardinal.hpp`.
* The amalgamated single header is handy for teaching and quick experiments. It trades compile time and foreign method call overhead for convenience.
* Fibers provide cooperative concurrency inside the VM.

## Roadmap

* Algebraic effect handler with multishot continuations
* Registries and optional typing hooks for effect handling experiments

## License

See `LICENSE`.

## Citation

If you use Cardinal in academic work, please cite the repository and mention the C++ rewrite focus on education and research.
