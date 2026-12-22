#!/usr/bin/env python3
"""Runs a game with the spike's OpenXR API layer on, and says whether the layer saw its frames.

    python run_with_layer.py --layer <folder of gubbins_xr_layer.json> --log <file.csv> -- <game> [arguments]

The variables are set for the game alone. Exit code: 0 where the layer timed frames, 1 where it did not, 2 where the
run could not start.
"""
import argparse
import csv
import ctypes
import os
import subprocess
import sys
from pathlib import Path

LAYER = "XR_APILAYER_GUBBINS_timing"


def is_elevated() -> bool:
    """The OpenXR loader ignores the layer's path in an elevated process."""
    if os.name == "nt":
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    return os.geteuid() == 0


def layer_environment(layer: Path, log: Path, base: dict[str, str]) -> dict[str, str]:
    environment = dict(base)
    environment["XR_API_LAYER_PATH"] = str(layer)
    asked = environment.get("XR_ENABLE_API_LAYERS", "")
    environment["XR_ENABLE_API_LAYERS"] = os.pathsep.join(name for name in (asked, LAYER) if name)
    environment["XR_LOADER_DEBUG"] = "info"
    environment["GUBBINS_XR_LAYER_LOG"] = str(log)
    return environment


def frames_timed(log: Path) -> int:
    """The frames the log says the layer timed; 0 where there is no log."""
    if not log.is_file():
        return 0
    with log.open(encoding="utf-8", newline="") as file:
        return next((int(row[1]) for row in csv.reader(file) if row and row[0] == "xrWaitFrame"), 0)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--layer", type=Path, required=True, help="the folder that holds gubbins_xr_layer.json")
    parser.add_argument("--log", type=Path, required=True, help="the file the layer writes its times to")
    parser.add_argument("command", nargs="+", help="the game and its arguments")
    arguments = parser.parse_args()
    layer = arguments.layer.resolve()
    if not (layer / "gubbins_xr_layer.json").is_file():
        print(f"There is no gubbins_xr_layer.json in {layer}.", file=sys.stderr)
        return 2
    if is_elevated():
        print("Run this without administrator rights: the OpenXR loader ignores the layer in an elevated process.",
              file=sys.stderr)
        return 2
    log = arguments.log.resolve()
    log.unlink(missing_ok=True)
    result = subprocess.run(arguments.command, env=layer_environment(layer, log, dict(os.environ)), check=False)
    frames = frames_timed(log)
    print(f"The game ended with {result.returncode}. The layer timed {frames} frames.")
    if log.is_file():
        print(log.read_text(encoding="utf-8"))
    return 0 if frames > 0 else 1


if __name__ == "__main__":
    sys.exit(main())
