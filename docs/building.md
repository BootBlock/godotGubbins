# Building godotGubbins from source

| Question | Section |
|---|---|
| What do I need? | [Requirements](#requirements) |
| How do I build it? | [Steps](#steps) |
| How do I run its tests? | [Native tests](#native-tests) |
| How do I check for Linux on another system? | [Check for Linux from another system](#check-for-linux-from-another-system) |
| How do I leave a module out? | [Modules](#modules) |
| How is the gain of a rewrite measured? | [The calibration pairs](#the-calibration-pairs) |
| Can another project use these build rules? | [Reusing the build rules](#reusing-the-build-rules) |
| Which engine API does it use? | [The engine API](#the-engine-api) |

## Requirements

- Godot 4.8 (to run the sample project).
- CMake 3.28 or later and Ninja.
- A C++20 compiler: MSVC 19.40 or later (Visual Studio 2022 17.10 or later) on Windows; GCC 13 or later or
  Clang 18 or later on Linux. The build refuses an older compiler.
- Python 3.11 or later (godot-cpp's binding generator and the repository's tools).

## Steps

1. Clone with the submodules (godot-cpp, the OpenXR headers, yyjson, and doctest for the native tests):
   `git clone --recurse-submodules https://github.com/BootBlock/godotGubbins.git` (or run
   `git submodule update --init` in an existing clone).
2. Configure into a folder outside the source tree. On Windows, run this from a
   "x64 Native Tools" prompt so MSVC is found:

   ```
   cmake -S . -B <build folder> -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
   ```

   Use `-DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release` for a release library.
   A library with `-DCMAKE_BUILD_TYPE=Debug` is not optimised. Its own work takes up to eight times as long, so do not
   measure a cost with it. The package has only libraries with `-DCMAKE_BUILD_TYPE=Release`.
3. Build: `cmake --build <build folder> --parallel <jobs>`. The library is written to
   `<build folder>/addons/gubbins/bin/`, with the [`pitwall`](pitwall.md) program for coding agents.
4. Try it in the sample project: `python tools/stage_project.py --bin <build folder>/addons/gubbins/bin`,
   then open `project/` in Godot 4.8, or run its checks headless:

   ```
   godot --headless --path project --import
   godot --headless --path project --script res://tests/run_tests.gd
   ```

   The checks take some minutes. `-- --only=check_docs,check_guide` runs only these groups of `project/tests/`.

## Native tests

The engine-free logic of the core and of the modules has unit tests (doctest, from the
`extern/doctest` submodule), built by default when godotGubbins is the top-level project. Run them
after a build:

```
ctest --test-dir <build folder> --output-on-failure
```

Configure with `-DGUBBINS_BUILD_TESTS=OFF` to leave them out.

## Check for Linux from another system

MSVC accepts code that GCC and Clang refuse with the warnings of the Linux build. Before you push a change in C++, compile
the files that it can affect with Clang for Linux:

```
python -m pip install ziglang==0.15.2
python tools/linux_compile_check.py --build <build folder>
```

The build folder is the one of your `template_debug` build. The check links and runs nothing, and GCC has a few warnings of
its own. So the build server still has the last word.

## Modules

Every module is built into the one library by default. To leave one out, configure with
`-DGUBBINS_MODULE_<NAME>=OFF` (for example `-DGUBBINS_MODULE_REDLINE=OFF`). Configuring fails when a
module that is on needs one that is off. The core cannot be left out. A project can also switch a
built module off at run time with the Project Setting `gubbins/modules/<name>/enabled` (a restart
applies it). The sample project's checks prove a switched-off module does nothing: write
`[gubbins]` and `modules/<name>/enabled=false` to `project/override.cfg`, run the checks with
`-- --<name>-off` (`--redline-off`, `--diagnose-off`, `--guide-off`, `--capture-off`,
`--counters-off`, `--gpu-passes-off`, `--benchmark-off`, `--xr-off`, `--remote-off` or `--advisor-off`), then delete the file.

A script asks `GubbinsModules.is_enabled(name)` whether a module runs, and `get_blocked_by(name)` which
module keeps it off. `GubbinsInfo.get_version()` gives the suite's version, and `get_library_status()` says
whether the loaded library is the one that the addon was packaged with.

The remote module (the link for a coding agent) is never in a `template_release` library, and the
package tool refuses one that has it. To check an open link, stage and import the sample project, then run
`python tools/remote_check.py --godot <editor binary> --probe <build folder>/tests/native/gubbins_remote_probe`.

XR (`-DGUBBINS_MODULE_XR=OFF` to leave it out) needs the `extern/openxr-sdk` submodule, for its
headers alone. To check a project that measures a headset where none is, write `[gubbins]`,
`xr/enabled=true`, `[xr]` and `openxr/enabled=true` to `project/override.cfg`, and run the checks with
`--xr-mode off` before the `--` and `--xr-on` after it.

The advisor (`-DGUBBINS_MODULE_ADVISOR=OFF` to leave it out) needs Diagnose and Guide: to build
without one of them, leave the advisor out too. Guide needs Diagnose in the same way. Benchmark
(`-DGUBBINS_MODULE_BENCHMARK=OFF`) needs Capture and GPU passes in the same way. At run time it
works with either switched off.

Counters (`-DGUBBINS_MODULE_COUNTERS=OFF` to leave it out) reads the machine through one file a
platform, which the build chooses: `counters_windows.cpp`, `counters_linux.cpp`, or, on any other
platform, a reader that answers that the platform has none. On Windows the library links no counter
library: it loads `pdh.dll` and `dxgi.dll` from the system folder only, at the first read that needs
one, so a system without one still loads the library and its counters say why they have no value.
On Linux it needs no library past the C library: it reads `/proc` and `/sys`.

## The calibration pairs

`project/calibration/native/` is a small C++ extension of its own, with its own CMake project. The
main build does not build it, and the package does not hold it. It is written as a project outside
this repository is, so it is also the example that the advisor's C++ prompt follows. It needs the
same compilers as the main build, and takes the same `GODOTCPP_TARGET` and `CMAKE_BUILD_TYPE`.

1. Stage the addon in the sample project (step 4 above).
2. Configure and build the pairs. The library is written to `project/calibration/bin/`, which Git
   ignores.

   ```
   cmake -S project/calibration/native -B <other build folder> -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
   cmake --build <other build folder> --parallel <jobs>
   ```

3. Import the project, then check that the versions agree:

   ```
   godot --headless --path project --import
   godot --headless --path project --script res://calibration/run_parity.gd
   ```

The check compares results, not times: no version is timed yet. To build the pairs outside this
repository, set `CALIBRATION_GODOT_NATIVE` (the path of `GodotNative.cmake`), `CALIBRATION_GODOT_CPP`
(the godot-cpp folder) and `CALIBRATION_OUTPUT_DIR`. [The pairs' own page](../project/calibration/README.md)
lists the shapes and what each version leaves out.

## Reusing the build rules

`cmake/godot-native/GodotNative.cmake` holds the rules any C++ GDExtension over godot-cpp can share:
the compiler minimums above, C++20, strict warnings and the extension library's naming. It names no
project, so another repository can include that file alone (for example from a pinned submodule)
and call its functions; the file's header lists them.

## The engine API

The build always targets the Godot 4.8 API: `GODOTCPP_API_VERSION` is fixed at `4.8`, and the
pinned godot-cpp commit carries that API file. CI compares it with the API dumped from the official
Godot 4.8 binary (`tools/check_api.py`).
