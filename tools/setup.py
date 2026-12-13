#!/usr/bin/env python3
"""Prepare a clone of godotGubbins for committing: the repository's own identity, LF line endings
and the personal-data hooks, all in this clone's configuration only (never the global one).
Then check that a deny list exists for the scan (see tools/pii_scan.py)."""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import pii_scan  # noqa: E402


def main() -> int:
    root = Path(subprocess.run(["git", "rev-parse", "--show-toplevel"], check=True, capture_output=True,
                               text=True).stdout.strip())
    name, email = pii_scan.NOREPLY_IDENTITY
    settings = {
        "user.name": name,
        "user.email": email,
        "core.hooksPath": ".githooks",
        "core.autocrlf": "false",
        "core.eol": "lf",
    }
    for key, value in settings.items():
        subprocess.run(["git", "-C", str(root), "config", "--local", key, value], check=True)
    for hook in (root / ".githooks").iterdir():
        hook.chmod(0o755)
    print(f"Identity, hooks and line endings set for {root.name}.")
    if pii_scan.load_deny_list() is None:
        print(f"No deny list yet: write the names to {pii_scan.deny_list_file()} (one a line), "
              "or set GUBBINS_PII_DENY. Commits are refused until one exists.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
