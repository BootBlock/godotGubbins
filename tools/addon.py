"""The addon folder and the libraries its .gdextension names: shared by the staging and packaging tools."""

from __future__ import annotations

import configparser
import hashlib
import shutil
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parents[1]
ADDON = ROOT / "addons" / "gubbins"
GDEXTENSION = ADDON / "gubbins.gdextension"
RES_PREFIX = "res://addons/gubbins/"
# The section the library reads at load to tell whether it is the build its package recorded
# (src/core/gubbins_info.cpp, BUILD_SECTION).
BUILD_SECTION = "gubbins_build"
# The pitwall program of each platform, by the key under which a missing one is reported.
PROGRAMS = {"windows.pitwall": PurePosixPath("bin/pitwall.exe"), "linux.pitwall": PurePosixPath("bin/pitwall")}


def library_files() -> dict[str, PurePosixPath]:
    """Each feature tag of the .gdextension's [libraries] section, and its path inside the addon folder."""
    parser = configparser.ConfigParser()
    parser.read(GDEXTENSION, encoding="utf-8")
    libraries = {}
    for tag, value in parser["libraries"].items():
        path = value.strip().strip('"')
        if not path.startswith(RES_PREFIX):
            raise ValueError(f"{tag} names {path}, outside {RES_PREFIX}")
        libraries[tag] = PurePosixPath(path[len(RES_PREFIX):])
    return libraries


def copy_addon(destination: Path, bin_folders: list[Path]) -> dict[str, PurePosixPath]:
    """Copy the addon's sources to `destination`, then every built library and pitwall program found in
    `bin_folders`, and record each copied library's SHA-256 in the copy's .gdextension. Returns the files
    that were not found, by feature tag or by their key in `PROGRAMS`."""
    if destination.exists():
        shutil.rmtree(destination)
    shutil.copytree(ADDON, destination, ignore=shutil.ignore_patterns("bin"))
    missing: dict[str, PurePosixPath] = {}
    recorded: dict[str, str] = {}
    for tag, relative in {**library_files(), **PROGRAMS}.items():
        sources = [folder / relative.name for folder in bin_folders if (folder / relative.name).is_file()]
        if not sources:
            missing[tag] = relative
            continue
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(sources[0], target)
        if tag in PROGRAMS:
            # A build artefact that was downloaded has lost this.
            target.chmod(0o755)
            continue
        recorded[tag] = hashlib.sha256(target.read_bytes()).hexdigest()
    lines = [f"\n[{BUILD_SECTION}]\n\n"] + [f'{tag} = "{digest}"\n' for tag, digest in sorted(recorded.items())]
    with open(destination / GDEXTENSION.name, "a", encoding="utf-8", newline="\n") as descriptor:
        descriptor.writelines(lines)
    return missing
