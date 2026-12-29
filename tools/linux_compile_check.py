#!/usr/bin/env python3
"""Compile the C++ files that a change can affect with Clang for Linux, also on a Windows computer. It links and runs nothing.

The regression it catches before CI does: code that MSVC takes, and that GCC and Clang refuse with the warnings of the Linux
build, such as an initialiser that leaves fields out. GCC has a few warnings of its own, so a green check is no proof for it.

Usage: linux_compile_check.py --build <build folder> [--base <commit>] [--jobs <n>] [--all | <file> ...]
Without files, it takes those that differ from --base (default: origin/main) and those that include a header that differs.
The build folder is one of this repository for template_debug, on any system: it has the generated headers. It needs the
Python package `ziglang`, whose Clang has the headers of Linux: python -m pip install ziglang==0.15.2
It exits with 0 when each file compiled.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE_WARNINGS = ROOT / "cmake" / "godot-native" / "GodotNative.cmake"
TARGET = "x86_64-linux-gnu.2.39"
# The folders whose C++ files belong to this repository, and those that an #include with quotes starts from.
SOURCES = ("src", "tests/native")
INCLUDES = ("src", "tests/native", "addons/gubbins/include")
SYSTEM_INCLUDES = ("extern/openxr-sdk/include", "extern/godot-cpp/include", "extern/yyjson/src", "extern/doctest")
DEFINITIONS = ("DEBUG_ENABLED", "GDEXTENSION", 'GUBBINS_VERSION="0"', "LINUX_ENABLED", "THREADS_ENABLED", "UNIX_ENABLED")
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)
# These need the headers of Windows.
WINDOWS = re.compile(r"_windows\.cpp$")


def warnings_of(cmake: str) -> list[str]:
    """The warnings of the Linux build, from the one place that has them."""
    found = re.search(r"PRIVATE((?: -W[\w-]+)+)\)", cmake)
    if found is None:
        raise SystemExit(f"{CMAKE_WARNINGS.name} has no list of -W options.")
    return found.group(1).split()


def affected(changed: set[str], texts: dict[str, str]) -> list[str]:
    """The .cpp files of `texts` that are in `changed`, or that include one of it, also through other headers."""
    users: dict[str, set[str]] = {}
    for name, text in texts.items():
        for included in INCLUDE.findall(text):
            for folder in (*INCLUDES, str(Path(name).parent.as_posix())):
                users.setdefault(f"{folder}/{included}", set()).add(name)
    reached, waiting = set(changed), list(changed)
    while waiting:
        for user in users.get(waiting.pop(), set()) - reached:
            reached.add(user)
            waiting.append(user)
    return sorted(name for name in reached if name in texts and name.endswith(".cpp") and not WINDOWS.search(name))


def git(*arguments: str) -> list[str]:
    return subprocess.run(["git", "-C", str(ROOT), *arguments], check=True, capture_output=True, encoding="utf-8").stdout.splitlines()


def fault_of(name: str, build: Path, folder: Path, warnings: list[str]) -> str:
    """What the compiler says of a file that it refuses, else an empty text."""
    system = [str(ROOT / one) for one in SYSTEM_INCLUDES] + [str(build / "extern" / "godot-cpp" / "gen" / "include")]
    command = [sys.executable, "-m", "ziglang", "c++", "-target", TARGET, "-std=c++20", "-fPIC", "-fvisibility=hidden",
               # Zig switches this on by itself, and godot-cpp then wants a definition.
               "-fno-sanitize=undefined", "-Wno-unused-command-line-argument", *warnings,
               *(f"-D{one}" for one in DEFINITIONS), *(f"-I{ROOT / one}" for one in INCLUDES), f"-I{build / 'gen' / 'gubbins'}",
               *(argument for one in system for argument in ("-isystem", one)), "-c", "-o", str(folder / (name.replace("/", "-") + ".o")), str(ROOT / name)]
    done = subprocess.run(command, capture_output=True, encoding="utf-8", errors="replace")
    return "" if done.returncode == 0 else done.stderr.strip() or f"exit code {done.returncode}"


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--base", default="origin/main")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 4))
    parser.add_argument("--all", action="store_true", help="every file")
    parser.add_argument("files", nargs="*", help="paths from the root of the repository")
    options = parser.parse_args(argv)
    build = options.build.resolve()
    if not (build / "extern" / "godot-cpp" / "gen" / "include").is_dir():
        raise SystemExit(f"{options.build} has no generated headers of godot-cpp. Build template_debug there first.")
    names = git("ls-files", "--cached", "--others", "--exclude-standard", "--", *(f"{folder}/*.{kind}" for folder in SOURCES for kind in ("cpp", "h")))
    texts = {name: (ROOT / name).read_text(encoding="utf-8") for name in names if (ROOT / name).is_file()}
    if options.files:
        changed = {Path(name).as_posix() for name in options.files}
        if unknown := changed - set(texts):
            raise SystemExit(f"Not a C++ file of this repository: {', '.join(sorted(unknown))}")
    else:
        # A file that was removed is in it too, so that a file that still includes it is compiled.
        changed = set(texts) if options.all else set(git("diff", "--name-only", git("merge-base", options.base, "HEAD")[0])) | set(git("ls-files", "--others", "--exclude-standard"))
    chosen = affected(changed, texts)
    warnings = warnings_of(CMAKE_WARNINGS.read_text(encoding="utf-8"))
    failed = 0
    with tempfile.TemporaryDirectory(prefix="gubbins-linux-") as folder, ThreadPoolExecutor(options.jobs) as pool:
        for name, fault in zip(chosen, pool.map(lambda one: fault_of(one, build, Path(folder), warnings), chosen)):
            if fault:
                failed += 1
                print(f"FAIL: {name}\n{fault}")
    print(f"{failed} of {len(chosen)} file(s) did not compile for Linux." if failed else f"All {len(chosen)} file(s) compile for Linux.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
