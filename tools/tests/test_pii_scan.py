"""Tests of tools/pii_scan.py.

Every forbidden value here is assembled at run time from harmless parts, and every fixture is
written to a temporary folder, so this file holds nothing the scan refuses and the repository's
own scan stays clean.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import pii_scan  # noqa: E402

AT = chr(64)
NAME = " ".join(["Ada", "Example"])
YEAR = "2026"
NAMED_COPYRIGHT_LINE = f"Copyright (c) {YEAR} {NAME}"
PERSONAL_EMAIL = AT.join(["someone", "mail.test"])
NOREPLY_EMAIL = AT.join(["123+someone", "users.noreply.github.com"])
DRIVE_PATH = "".join(["D", ":", "\\", "Work", "\\", "game"])
ESCAPED_DRIVE_PATH = "".join(["D", ":", "\\\\", "Work"])
FORWARD_DRIVE_PATH = "".join(["D", ":", "/", "Work"])
HOME_PATH = "/".join(["", "home", "ada", "game"])
MAC_HOME = "/".join(["", "Users", "ada", "game"])
MSYS_HOME = "/".join(["", "c", "Users", "ada", "game"])
WSL_HOME = "/".join(["", "mnt", "c", "Users", "ada"])
MACHINE = "-".join(["DESKTOP", "AB12CD3"])


def kinds(findings: list[pii_scan.Finding]) -> list[str]:
    return [finding.kind for finding in findings]


class ScanTextTests(unittest.TestCase):
    def setUp(self) -> None:
        self.scanner = pii_scan.Scanner([NAME])

    def test_each_forbidden_kind_is_refused(self) -> None:
        cases = [
            ("email", f"contact {PERSONAL_EMAIL}", "email address"),
            ("drive path", f"see {DRIVE_PATH}", "drive-letter path"),
            ("escaped drive path", f"see {ESCAPED_DRIVE_PATH}", "drive-letter path"),
            ("forward-slash drive path", f"see {FORWARD_DRIVE_PATH}", "drive-letter path"),
            ("Linux home path", f"see {HOME_PATH}", "home-folder path"),
            ("macOS home path", f"see {MAC_HOME}", "home-folder path"),
            ("Git Bash home path", f"see {MSYS_HOME}", "home-folder path"),
            ("WSL home path", f"see {WSL_HOME}", "home-folder path"),
            ("machine name", f"built on {MACHINE}", "machine name"),
            ("name", f"written by {NAME}", "deny-listed name"),
        ]
        for label, text, kind in cases:
            with self.subTest(label):
                self.assertEqual(kinds(self.scanner.scan_text("src/a.cpp", text)), [kind])

    def test_clean_text_passes(self) -> None:
        text = "\n".join([
            f"author {NOREPLY_EMAIL}",
            AT.join(["user", "example.com"]),
            "res://addons/gubbins/bin and user://gubbins/evidence",
            "https://docs.godotengine.org/en/stable/",
            "A desktop platform; Windows and Linux.",
        ])
        self.assertEqual(self.scanner.scan_text("README.md", text), [])

    def test_name_in_any_form_is_refused(self) -> None:
        for form in ["ada example", "Ada.Example", "ADA_EXAMPLE", "AdaExample", "Ada  Example"]:
            with self.subTest(form=form):
                self.assertEqual(kinds(self.scanner.scan_text("src/a.cpp", form)), ["deny-listed name"])

    def test_no_file_is_exempt(self) -> None:
        for path in ["LICENSE", "README.md", "THIRD-PARTY-NOTICES.md"]:
            with self.subTest(path=path):
                self.assertEqual(kinds(self.scanner.scan_text(path, NAMED_COPYRIGHT_LINE)), ["deny-listed name"])

    def test_finding_never_prints_a_deny_listed_name(self) -> None:
        (finding,) = self.scanner.scan_text("src/a.cpp", NAME)
        self.assertNotIn(NAME.split()[0], str(finding))


class IdentityTests(unittest.TestCase):
    def test_only_the_noreply_identity_passes(self) -> None:
        scanner = pii_scan.Scanner([])
        self.assertEqual(scanner.scan_identity("author", *pii_scan.NOREPLY_IDENTITY), [])
        self.assertEqual(kinds(scanner.scan_identity("author", "BootBlock", PERSONAL_EMAIL)), ["identity"])
        self.assertEqual(kinds(scanner.scan_identity("author", NAME, pii_scan.NOREPLY_IDENTITY[1])), ["identity"])


class DenyListTests(unittest.TestCase):
    def test_entries_split_on_newlines_and_semicolons(self) -> None:
        self.assertEqual(pii_scan.parse_deny_entries(f"{NAME};second\n# comment\n\nthird"), [NAME, "second", "third"])


class RepositoryTestCase(unittest.TestCase):
    """A real repository in a temporary folder, which the scan reads through its command line."""

    def setUp(self) -> None:
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        self.env = {**os.environ, "GUBBINS_PII_DENY": NAME}
        self.env.pop("GUBBINS_PII_DENY_FILE", None)
        self.git("init", "-q", "-b", "main")
        self.git("config", "user.name", pii_scan.NOREPLY_IDENTITY[0])
        self.git("config", "user.email", pii_scan.NOREPLY_IDENTITY[1])
        self.git("config", "core.autocrlf", "false")

    def tearDown(self) -> None:
        self.folder.cleanup()

    def git(self, *args: str) -> None:
        subprocess.run(["git", *args], cwd=self.root, check=True, capture_output=True, env=self.env)

    def scan(self, *args: str, env: dict[str, str] | None = None) -> int:
        script = TOOLS / "pii_scan.py"
        return subprocess.run([sys.executable, str(script), *args], cwd=self.root, capture_output=True,
                              env=env or self.env).returncode

    def write(self, path: str, text: str) -> None:
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8", newline="\n")


class CommandLineTests(RepositoryTestCase):
    """The hooks' and CI's entry points."""

    def test_staged_file_with_personal_data_fails(self) -> None:
        self.write("src/a.cpp", "int main() { return 0; }\n")
        self.git("add", "-A")
        self.assertEqual(self.scan("--staged"), 0)
        self.write("src/b.cpp", f"// {DRIVE_PATH}\n")
        self.git("add", "-A")
        self.assertEqual(self.scan("--staged"), 1)

    def test_tree_and_history(self) -> None:
        self.write("README.md", "A clean file.\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "Add the readme")
        self.assertEqual(self.scan("--tree", "--history"), 0)
        self.git("commit", "-q", "--allow-empty", "-m", f"Thanks to {NAME}")
        self.assertEqual(self.scan("--history"), 1)

    def test_history_refuses_another_identity(self) -> None:
        self.git("-c", "user.email=" + PERSONAL_EMAIL, "commit", "-q", "--allow-empty", "-m", "Start")
        self.assertEqual(self.scan("--history"), 1)

    def test_identity_mode_reads_the_next_commits_identity(self) -> None:
        self.assertEqual(self.scan("--identity"), 0)
        self.git("config", "user.email", PERSONAL_EMAIL)
        self.assertEqual(self.scan("--identity"), 1)

    def test_message_mode(self) -> None:
        self.write("message.txt", f"Fix the panel\n\nSeen on {MACHINE}\n")
        self.assertEqual(self.scan("--message", "message.txt"), 1)

    def test_no_deny_list_is_an_error_not_a_pass(self) -> None:
        env = {key: value for key, value in self.env.items() if not key.startswith("GUBBINS_PII_DENY")}
        env["GUBBINS_PII_DENY_FILE"] = str(self.root / "absent.txt")
        self.assertEqual(self.scan("--tree", env=env), 2)

    def test_an_empty_deny_list_is_an_error_not_a_pass(self) -> None:
        empty_file = self.root / "empty.txt"
        empty_file.write_text("# nothing yet\n", encoding="utf-8")
        for env in [{**self.env, "GUBBINS_PII_DENY": ""} | {"GUBBINS_PII_DENY_FILE": str(empty_file)},
                    {**self.env, "GUBBINS_PII_DENY": " ; "} | {"GUBBINS_PII_DENY_FILE": str(empty_file)}]:
            with self.subTest(deny=env["GUBBINS_PII_DENY"]):
                self.assertEqual(self.scan("--tree", env=env), 2)


class LicenceTextTests(RepositoryTestCase):
    """The one place where another author's address is accepted: his licence, repeated word for word."""

    FILE, SUBMODULE = pii_scan.LICENCE_TEXTS[0].file, pii_scan.LICENCE_TEXTS[0].submodule
    LICENCE_LINE = f"Copyright (c) {YEAR} Somebody <{PERSONAL_EMAIL}>"

    def setUp(self) -> None:
        super().setUp()
        self.module = self.root / self.SUBMODULE
        self.module.mkdir(parents=True)
        self.git("init", "-q", "-b", "main", str(self.module))
        self.commit_licence(self.LICENCE_LINE)
        self.git("add", self.SUBMODULE)

    def commit_licence(self, line: str) -> None:
        (self.module / pii_scan.LICENCE_TEXTS[0].licence).write_bytes(f"MIT License\r\n\r\n{line}\r\n".encode())
        self.git("-C", str(self.module), "add", "-A")
        self.git("-C", str(self.module), "-c", "user.name=a", "-c", "user.email=a", "commit", "-q", "-m", "Licence")

    def scan_file(self, path: str, text: str) -> set[int]:
        self.write(path, text)
        self.git("add", path)
        found = {self.scan("--staged"), self.scan("--tree")}
        self.git("rm", "-q", "-f", path)
        return found

    def test_the_licence_line_passes_and_every_other_address_fails(self) -> None:
        other = AT.join(["other", "mail.test"])
        cases = [
            ("the licence", self.FILE, f"## A\n\n{self.LICENCE_LINE}\n", 0),
            ("another address beside it", self.FILE, f"{self.LICENCE_LINE}\nAsk {other}\n", 1),
            ("the same address in another line", self.FILE, f"Ask {PERSONAL_EMAIL}\n", 1),
            ("more text on the licence line", self.FILE, f"{self.LICENCE_LINE} {other}\n", 1),
            ("the licence line in another file", "README.md", f"{self.LICENCE_LINE}\n", 1),
            ("the same file name in a folder", f"docs/{self.FILE}", f"{self.LICENCE_LINE}\n", 1),
        ]
        for label, path, text, code in cases:
            with self.subTest(label):
                self.assertEqual(self.scan_file(path, text), {code})

    def test_the_other_rules_hold_on_a_licence_line(self) -> None:
        self.commit_licence(NAMED_COPYRIGHT_LINE)
        self.git("add", self.SUBMODULE)
        self.assertEqual(self.scan_file(self.FILE, NAMED_COPYRIGHT_LINE + "\n"), {1})

    def test_only_the_pinned_commit_gives_the_text(self) -> None:
        newer = f"Ask {PERSONAL_EMAIL}"
        self.commit_licence(newer)
        self.assertEqual(self.scan_file(self.FILE, newer + "\n"), {1})
        self.assertEqual(self.scan_file(self.FILE, self.LICENCE_LINE + "\n"), {0})

    def test_a_submodule_that_is_not_fetched_gives_no_permission(self) -> None:
        self.module.rename(self.root / "elsewhere")
        self.module.mkdir()
        self.assertEqual(self.scan_file(self.FILE, self.LICENCE_LINE + "\n"), {1})

    def test_the_hook_of_a_worktree_reads_the_submodule(self) -> None:
        self.write(self.FILE, self.LICENCE_LINE + "\n")
        self.git("add", self.FILE)
        hook = {**self.env, "GIT_DIR": str(self.root / ".git"), "GIT_INDEX_FILE": str(self.root / ".git" / "index"),
                "GIT_WORK_TREE": str(self.root)}
        self.assertEqual(self.scan("--staged", env=hook), 0)


class NoticesTests(unittest.TestCase):
    def test_the_notices_repeat_each_licence_word_for_word(self) -> None:
        for text in pii_scan.LICENCE_TEXTS:
            with self.subTest(text.submodule):
                licence = (TOOLS.parent / text.submodule / text.licence).read_text(encoding="utf-8").strip()
                self.assertIn(f"```\n{licence}\n```", (TOOLS.parent / text.file).read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
