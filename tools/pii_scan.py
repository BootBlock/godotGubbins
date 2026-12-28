#!/usr/bin/env python3
"""Refuse personal data in godotGubbins: files, commit messages and commit identities.

Modes:
  --staged            the files staged for the next commit (the pre-commit hook)
  --message <file>    a commit message (the commit-msg hook)
  --identity          the author and committer of the next commit (the pre-commit hook)
  --tree              every tracked file (CI)
  --history           every commit reachable from HEAD: identity and message (CI)

The deny list of names is kept outside the repository: the environment variable
GUBBINS_PII_DENY (entries separated by newlines or semicolons), or the file named by
GUBBINS_PII_DENY_FILE, or the user's config file (see deny_list_file()). A run with no deny
list fails, so a missing list can never pass for a clean scan.

A licence notice of another author is never changed, so an e-mail address in one is accepted in one place only: see
LicenceText. Every other rule holds for that line too.

Exit codes: 0 clean, 1 personal data found, 2 the scan could not run.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path, PurePosixPath

NOREPLY_IDENTITY = ("BootBlock", "18527642+BootBlock@users.noreply.github.com")

EMAIL = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}")
ALLOWED_EMAIL = re.compile(
    r"(?:\d+\+[A-Za-z0-9-]+@users\.noreply\.github\.com"
    r"|[A-Za-z0-9._%+-]+@example\.(?:com|org|net))$",
    re.IGNORECASE,
)
# One or more separators, so a path escaped in source (doubled backslashes) is caught as well.
DRIVE_PATH = re.compile(r"(?<![A-Za-z0-9])[A-Za-z]:[\\/]+(?=[^\s\\/])")
# Also after a drive mount, as Git Bash, MSYS, Cygwin and WSL write a Windows home folder.
HOME_PATH = re.compile(r"(?:(?<![A-Za-z0-9])|(?<=/[A-Za-z]))(?:/Users/|/home/)[A-Za-z0-9._-]+")
MACHINE_NAME = re.compile(r"\b(?:DESKTOP|LAPTOP)-[A-Z0-9]{7}\b|\bWIN-[A-Z0-9]{11}\b")


@dataclass(frozen=True)
class LicenceText:
    """The licence of a pinned submodule, which one file of the repository repeats word for word. In that file, a line
    equal to a line of the licence may hold its author's e-mail address."""

    file: str
    submodule: str
    licence: str


LICENCE_TEXTS = (LicenceText("THIRD-PARTY-NOTICES.md", "extern/yyjson", "LICENSE"),)


@dataclass(frozen=True)
class Finding:
    where: str
    line: int
    kind: str
    text: str

    def __str__(self) -> str:
        return f"{self.where}:{self.line}: {self.kind}: {self.text}"


def deny_list_file() -> Path:
    """The user's own deny-list file, outside any repository."""
    if os.name == "nt":
        base = Path(os.environ.get("APPDATA", Path.home() / "AppData" / "Roaming"))
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config"))
    return base / "gubbins" / "pii-deny.txt"


def parse_deny_entries(text: str) -> list[str]:
    entries = []
    for raw in re.split(r"[;\r\n]+", text):
        entry = raw.strip()
        if entry and not entry.startswith("#"):
            entries.append(entry)
    return entries


def load_deny_list() -> list[str] | None:
    """The deny-listed names, or None when no list is configured. An empty list counts as none
    (an unset CI secret arrives as an empty variable), so it can never pass for a clean scan."""
    if os.environ.get("GUBBINS_PII_DENY", "").strip():
        entries = parse_deny_entries(os.environ["GUBBINS_PII_DENY"])
    else:
        named = os.environ.get("GUBBINS_PII_DENY_FILE")
        path = Path(named) if named else deny_list_file()
        if not path.is_file():
            return None
        entries = parse_deny_entries(path.read_text(encoding="utf-8"))
    return entries or None


def name_pattern(name: str) -> re.Pattern[str]:
    """Matches a name in any spacing, case or joiner: 'Ada Example', 'ada.example', 'AdaExample'."""
    parts = [re.escape(part) for part in name.split()]
    return re.compile(r"(?<![A-Za-z0-9])" + r"[\s._-]*".join(parts) + r"(?![A-Za-z0-9])", re.IGNORECASE)


class Scanner:
    def __init__(self, deny_names: list[str]) -> None:
        self._names = [(name, name_pattern(name)) for name in deny_names]

    def scan_text(self, where: str, text: str, licence_lines: frozenset[str] = frozenset()) -> list[Finding]:
        """The findings of a text. A line that is one of `licence_lines` may hold an e-mail address, and nothing else."""
        findings: list[Finding] = []
        for number, line in enumerate(text.splitlines(), start=1):
            for match in EMAIL.finditer(line):
                if not ALLOWED_EMAIL.match(match.group(0)) and line not in licence_lines:
                    findings.append(Finding(where, number, "email address", match.group(0)))
            for match in DRIVE_PATH.finditer(line):
                findings.append(Finding(where, number, "drive-letter path", line[match.start():match.start() + 12]))
            for match in HOME_PATH.finditer(line):
                findings.append(Finding(where, number, "home-folder path", match.group(0)))
            for match in MACHINE_NAME.finditer(line):
                findings.append(Finding(where, number, "machine name", match.group(0)))
            for _, pattern in self._names:
                if pattern.search(line):
                    findings.append(Finding(where, number, "deny-listed name", "(withheld)"))
        return findings

    def scan_identity(self, where: str, name: str, email: str) -> list[Finding]:
        if (name, email) == NOREPLY_IDENTITY:
            return []
        return [Finding(where, 0, "identity", "not the repository's noreply identity")]


def git(*args: str, cwd: Path | None = None, env: dict[str, str] | None = None) -> bytes:
    return subprocess.run(["git", *args], cwd=cwd, env=env, check=True, capture_output=True).stdout


def licence_lines(path: str) -> frozenset[str]:
    """The lines of the licences that the file `path` repeats, each read from the submodule at its pinned commit. A
    submodule that is not fetched gives no line, so its author's address is then a finding."""
    lines: set[str] = set()
    for text in LICENCE_TEXTS:
        if text.file != path:
            continue
        root = Path(git("rev-parse", "--show-toplevel").decode().strip())
        entry = git("ls-files", "-s", "--", text.submodule, cwd=root).decode().split()
        if not entry or entry[0] != "160000":
            continue
        # A hook runs with the variables of the outer repository, which would lead git away from the submodule.
        env = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
        try:
            licence = git("cat-file", "blob", f"{entry[1]}:{text.licence}", cwd=root / text.submodule, env=env)
        except (subprocess.CalledProcessError, OSError):
            print(f"pii_scan: {path} repeats the licence of {text.submodule}, which is not fetched. "
                  f"Run: git submodule update --init {text.submodule}", file=sys.stderr)
            continue
        lines.update(licence.decode("utf-8").splitlines())
    return frozenset(lines)


def decode(blob: bytes) -> str | None:
    """The text of a file, or None for a binary one."""
    if b"\0" in blob[:8192]:
        return None
    return blob.decode("utf-8", errors="replace")


def scan_staged(scanner: Scanner) -> list[Finding]:
    names = git("diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z").decode().split("\0")
    findings: list[Finding] = []
    for path in filter(None, names):
        if git("ls-files", "-s", "--", path).startswith(b"160000"):
            continue
        text = decode(git("show", f":{path}"))
        if text is not None:
            findings += scanner.scan_text(path, text, licence_lines(path))
    return findings


def scan_tree(scanner: Scanner) -> list[Finding]:
    root = Path(git("rev-parse", "--show-toplevel").decode().strip())
    findings: list[Finding] = []
    for entry in git("ls-files", "-s", "-z").decode().split("\0"):
        if not entry:
            continue
        mode, _, _, path = entry.split(None, 3)
        if mode == "160000":
            continue
        text = decode((root / path).read_bytes())
        if text is not None:
            findings += scanner.scan_text(str(PurePosixPath(path)), text, licence_lines(path))
    return findings


def ident(variable: str) -> tuple[str, str]:
    match = re.match(r"^(.*) <(.*)> \d+ [+-]\d{4}$", git("var", variable).decode().strip())
    return (match.group(1), match.group(2)) if match else ("", "")


def scan_identity(scanner: Scanner) -> list[Finding]:
    findings: list[Finding] = []
    for variable, label in (("GIT_AUTHOR_IDENT", "author"), ("GIT_COMMITTER_IDENT", "committer")):
        findings += scanner.scan_identity(label, *ident(variable))
    return findings


def scan_history(scanner: Scanner) -> list[Finding]:
    if not git("rev-parse", "--verify", "--quiet", "HEAD").strip():
        return []
    log = git("log", "-z", "--format=%H%x1f%an%x1f%ae%x1f%cn%x1f%ce%x1f%B").decode("utf-8", errors="replace")
    findings: list[Finding] = []
    for record in filter(None, log.split("\0")):
        sha, author, author_email, committer, committer_email, message = record.split("\x1f", 5)
        where = f"commit {sha[:10]}"
        findings += scanner.scan_identity(f"{where} author", author, author_email)
        findings += scanner.scan_identity(f"{where} committer", committer, committer_email)
        findings += scanner.scan_text(f"{where} message", message)
    return findings


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--staged", action="store_true")
    parser.add_argument("--identity", action="store_true")
    parser.add_argument("--message", type=Path)
    parser.add_argument("--tree", action="store_true")
    parser.add_argument("--history", action="store_true")
    options = parser.parse_args(argv)
    if not (options.staged or options.identity or options.message or options.tree or options.history):
        parser.error("choose at least one mode")

    deny = load_deny_list()
    if deny is None:
        print(f"pii_scan: no deny list. Set GUBBINS_PII_DENY or GUBBINS_PII_DENY_FILE, or write {deny_list_file()}.",
              file=sys.stderr)
        return 2
    scanner = Scanner(deny)

    try:
        findings: list[Finding] = []
        if options.staged:
            findings += scan_staged(scanner)
        if options.identity:
            findings += scan_identity(scanner)
        if options.message:
            findings += scanner.scan_text("commit message", options.message.read_text(encoding="utf-8"))
        if options.tree:
            findings += scan_tree(scanner)
        if options.history:
            findings += scan_history(scanner)
    except (subprocess.CalledProcessError, OSError) as error:
        print(f"pii_scan: could not run: {error}", file=sys.stderr)
        return 2

    for finding in findings:
        print(finding, file=sys.stderr)
    if findings:
        print(f"pii_scan: {len(findings)} finding(s). Nothing personal may enter this repository.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
