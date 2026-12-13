#!/usr/bin/env python3
"""Build the release zip: one top folder, addons/gubbins/, with every library the .gdextension
names, the licence and the third-party notices. Fails when any named library is missing, so a
release can never ship a platform stale or absent.

Usage: package.py --bin <folder> [--bin <folder> ...] --out <zip path>
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path

import addon


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--bin", action="append", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    options = parser.parse_args(argv)
    with tempfile.TemporaryDirectory() as folder:
        staged = Path(folder) / "addons" / "gubbins"
        missing = addon.copy_addon(staged, options.bin)
        if missing:
            print("package: missing libraries: " + ", ".join(sorted(missing)), file=sys.stderr)
            return 1
        for name in ("LICENSE", "THIRD-PARTY-NOTICES.md"):
            shutil.copy2(addon.ROOT / name, staged / name)
        options.out.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(options.out, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(staged.rglob("*")):
                if path.is_file():
                    archive.write(path, path.relative_to(folder).as_posix())
    digest = hashlib.sha256(options.out.read_bytes()).hexdigest()
    options.out.with_name(options.out.name + ".sha256").write_text(f"{digest}  {options.out.name}\n", encoding="utf-8")
    print(f"Packaged {options.out} (sha256 {digest}).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
