#!/usr/bin/env python3
"""Copy the addon and the libraries built so far into the sample project (project/addons/gubbins),
which is never committed. At least one library for this machine's platform must be among them, or
the project could not load the addon; every named library that is absent is listed.

It also adds the addon to the project's extension list (.godot/extension_list.cfg), as the editor does when it
first opens the project. Godot 4.8's headless --import crashes on exit when it discovers a new
extension during its first scan (the editor's own first open does not), so a project staged here
imports headless as one the editor has already opened.

Usage: stage_project.py --bin <folder with built libraries> [--bin <another>] [--project <folder>]
"""

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

import addon


def list_extension(extension_list: Path, entry: str) -> None:
    """Add `entry` to a project's extension list, keeping every extension already listed."""
    listed = extension_list.read_text(encoding="utf-8").splitlines() if extension_list.is_file() else []
    if entry in listed:
        return
    extension_list.parent.mkdir(parents=True, exist_ok=True)
    extension_list.write_text("\n".join([*filter(None, listed), entry]) + "\n", encoding="utf-8", newline="\n")


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bin", action="append", type=Path, required=True)
    parser.add_argument("--project", type=Path, default=addon.ROOT / "project",
                        help="the Godot project to stage into (default: the sample project)")
    options = parser.parse_args(argv)
    destination = options.project / "addons" / "gubbins"
    missing = addon.copy_addon(destination, options.bin)
    host = "windows" if os.name == "nt" else "linux"
    host_tags = [tag for tag in addon.library_files() if tag.startswith(host + ".")]
    for tag in sorted(missing):
        print(f"stage_project: no file for {tag} ({missing[tag].name}).", file=sys.stderr)
    if all(tag in missing for tag in host_tags):
        print(f"stage_project: no {host} library found in " + ", ".join(map(str, options.bin)), file=sys.stderr)
        return 1
    list_extension(options.project / ".godot" / "extension_list.cfg", addon.RES_PREFIX + addon.GDEXTENSION.name)
    staged = len(set(addon.library_files()) - set(missing))
    print(f"Staged the addon with {staged} librar{'y' if staged == 1 else 'ies'} into {destination}.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
