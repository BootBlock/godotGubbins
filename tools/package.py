#!/usr/bin/env python3
"""Build the release zip: one top folder, addons/gubbins/, with every library the .gdextension
names, the pitwall programs, the licence and the third-party notices. Fails when any of these is missing, so a
release can never ship a platform stale or absent, and when a release library has the link for agents,
so nobody can open a released game through it.

Usage: package.py --bin <folder> [--bin <folder> ...] --out <zip path>
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import stat
import sys
import tempfile
import zipfile
from pathlib import Path

import addon

# Names that only the remote module compiles in: the variable that opens a link, and its class.
LINK_NAMES = (b"GUBBINS_PITWALL", b"GubbinsRemote")
PROGRAM_PATHS = {path.as_posix() for path in addon.PROGRAMS.values()}


def link_faults(addon_folder: Path) -> list[str]:
    """What is wrong with the link's names in the libraries of `addon_folder`. A debug library must have every name:
    without that, a new name in the source would leave this check with nothing to find."""
    faults = []
    for tag, relative in addon.library_files().items():
        library = (addon_folder / relative).read_bytes()
        is_release = tag.split(".")[1] == "release"
        for name in LINK_NAMES:
            if is_release == (name in library):
                faults.append(f"{relative.name} {'has' if is_release else 'does not have'} {name.decode()}")
    return faults


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bin", action="append", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    options = parser.parse_args(argv)
    with tempfile.TemporaryDirectory() as folder:
        staged = Path(folder) / "addons" / "gubbins"
        missing = addon.copy_addon(staged, options.bin)
        if missing:
            print("package: missing files: " + ", ".join(sorted(missing)), file=sys.stderr)
            return 1
        faults = link_faults(staged)
        if faults:
            print("package: the link for agents is in debug libraries only, but " + "; ".join(faults), file=sys.stderr)
            return 1
        for name in ("LICENSE", "THIRD-PARTY-NOTICES.md"):
            shutil.copy2(addon.ROOT / name, staged / name)
        options.out.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(options.out, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(staged.rglob("*")):
                if path.is_file():
                    member = zipfile.ZipInfo.from_file(path, path.relative_to(folder).as_posix())
                    member.compress_type = zipfile.ZIP_DEFLATED
                    if path.relative_to(staged).as_posix() in PROGRAM_PATHS:
                        # Also when the package is built on Windows, whose files have no such right.
                        member.create_system = 3
                        member.external_attr = (stat.S_IFREG | 0o755) << 16
                    archive.writestr(member, path.read_bytes())
    digest = hashlib.sha256(options.out.read_bytes()).hexdigest()
    options.out.with_name(options.out.name + ".sha256").write_text(f"{digest}  {options.out.name}\n", encoding="utf-8")
    print(f"Packaged {options.out} (sha256 {digest}).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
