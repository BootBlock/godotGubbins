# Building godotGubbins from source

## Requirements

- Godot 4.8 (to run the sample project).
- CMake 3.28 or later and Ninja.
- A C++20 compiler: MSVC 19.40 or later (Visual Studio 2022 17.10 or later) on Windows; GCC 13 or later or
  Clang 18 or later on Linux. The build refuses an older compiler.
- Python 3.11 or later (godot-cpp's binding generator and the repository's tools).

## Steps

1. Clone with the submodules (godot-cpp, and doctest for the native tests):
   `git clone --recurse-submodules https://github.com/BootBlock/godotGubbins.git` (or run
   `git submodule update --init` in an existing clone).
2. Configure into a folder outside the source tree. On Windows, run this from a
   "x64 Native Tools" prompt so MSVC is found:

   ```
   cmake -S . -B <build folder> -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGODOTCPP_TARGET=template_debug
   ```

   Use `-DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release` for a release library.
3. Build: `cmake --build <build folder> --parallel <jobs>`. The library is written to
   `<build folder>/addons/gubbins/bin/`.
4. Try it in the sample project: `python tools/stage_project.py --bin <build folder>/addons/gubbins/bin`,
   then open `project/` in Godot 4.8, or run its checks headless:

   ```
   godot --headless --path project --import
   godot --headless --path project --script res://tests/run_tests.gd
   ```

## Native tests

The core's engine-free logic has unit tests (doctest, from the `extern/doctest` submodule), built
by default when godotGubbins is the top-level project. Run them after a build:

```
ctest --test-dir <build folder> --output-on-failure
```

Configure with `-DGUBBINS_BUILD_TESTS=OFF` to leave them out.

## Modules

Every module is built into the one library by default. To leave one out, configure with
`-DGUBBINS_MODULE_<NAME>=OFF` (for example `-DGUBBINS_MODULE_REDLINE=OFF`). Configuring fails when a
module that is on needs one that is off. The core cannot be left out. A project can also switch a
built module off at run time with the Project Setting `gubbins/modules/<name>/enabled` (a restart
applies it). The sample project's checks prove a switched-off module does nothing: write
`[gubbins]` and `modules/<name>/enabled=false` to `project/override.cfg`, run the checks with
`-- --<name>-off` (`--redline-off`, `--diagnose-off`, `--guide-off`, `--capture-off` or
`--counters-off`), then delete the file.

Counters (`-DGUBBINS_MODULE_COUNTERS=OFF` to leave it out) reads the machine through one file a
platform, which the build chooses: `counters_windows.cpp`, `counters_linux.cpp`, or, on any other
platform, a reader that answers that the platform has none. On Windows the library links no counter
library: it loads `pdh.dll` and `dxgi.dll` from the system folder only, at the first read that needs
one, so a system without one still loads the library and its counters say why they have no value.
On Linux it needs no library past the C library: it reads `/proc` and `/sys`.

## Reusing the build rules

`cmake/godot-native/GodotNative.cmake` holds the rules any C++ GDExtension over godot-cpp can share:
the compiler minimums above, C++20, strict warnings and the extension library's naming. It names no
project, so another repository can include that file alone (for example from a pinned submodule)
and call its functions; the file's header lists them.

## The engine API

The build always targets the Godot 4.8 API: `GODOTCPP_API_VERSION` is fixed at `4.8`, and the
pinned godot-cpp commit carries that API file. CI compares it with the API dumped from the official
Godot 4.8 binary (`tools/check_api.py`).
