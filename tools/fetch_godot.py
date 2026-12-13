#!/usr/bin/env python3
"""Download an official Godot release for CI, verify it against the release's SHA512-SUMS.txt,
and unpack it. Prints the path of the headless-capable binary (the console build on Windows).

Usage: fetch_godot.py --version 4.8-stable --platform linux|windows --out <folder> [--github-env]
With --github-env, the path is also written to $GITHUB_ENV as GODOT_BIN.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import stat
import sys
import urllib.request
import zipfile
from pathlib import Path

RELEASES = "https://github.com/godotengine/godot/releases/download"
ARCHIVES = {
    "linux": ("Godot_v{version}_linux.x86_64.zip", "Godot_v{version}_linux.x86_64"),
    "windows": ("Godot_v{version}_win64.exe.zip", "Godot_v{version}_win64_console.exe"),
}


def fetch(url: str) -> bytes:
    with urllib.request.urlopen(url, timeout=300) as response:
        return response.read()


def expected_digest(sums: str, archive: str) -> str:
    for line in sums.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[1].lstrip("*") == archive:
            return parts[0].lower()
    raise LookupError(f"{archive} is not listed in SHA512-SUMS.txt")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--version", required=True)
    parser.add_argument("--platform", required=True, choices=sorted(ARCHIVES))
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--github-env", action="store_true")
    options = parser.parse_args(argv)

    archive_template, binary_template = ARCHIVES[options.platform]
    archive = archive_template.format(version=options.version)
    base = f"{RELEASES}/{options.version}"
    data = fetch(f"{base}/{archive}")
    digest = hashlib.sha512(data).hexdigest()
    expected = expected_digest(fetch(f"{base}/SHA512-SUMS.txt").decode("utf-8"), archive)
    if digest != expected:
        print(f"fetch_godot: {archive} does not match its published SHA-512.", file=sys.stderr)
        return 1

    options.out.mkdir(parents=True, exist_ok=True)
    zip_path = options.out / archive
    zip_path.write_bytes(data)
    with zipfile.ZipFile(zip_path) as unpacked:
        unpacked.extractall(options.out)
    zip_path.unlink()
    binary = options.out / binary_template.format(version=options.version)
    if not binary.is_file():
        print(f"fetch_godot: {binary.name} is not in {archive}.", file=sys.stderr)
        return 1
    binary.chmod(binary.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print(binary)
    if options.github_env:
        with open(os.environ["GITHUB_ENV"], "a", encoding="utf-8") as env:
            env.write(f"GODOT_BIN={binary.as_posix()}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
