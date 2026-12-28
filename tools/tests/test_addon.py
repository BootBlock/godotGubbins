"""Tests of the addon tools: the libraries named by the .gdextension, and the package's refusal
to ship without every one of them, or with the link for agents in a release library."""

from __future__ import annotations

import configparser
import hashlib
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import addon  # noqa: E402
import package  # noqa: E402

V1_TAGS = {"windows.debug.x86_64", "windows.release.x86_64", "linux.debug.x86_64", "linux.release.x86_64"}

PROGRAM_NAMES = ["pitwall.exe", "pitwall"]


class LibraryTests(unittest.TestCase):
    def test_gdextension_names_both_builds_of_each_v1_platform(self) -> None:
        self.assertEqual(set(addon.library_files()), V1_TAGS)

    def test_library_names_follow_the_build_output_names(self) -> None:
        for tag, path in addon.library_files().items():
            platform, build, arch = tag.split(".")
            suffix = ".dll" if platform == "windows" else ".so"
            with self.subTest(tag=tag):
                self.assertEqual(path.name, f"libgubbins.{platform}.template_{build}.{arch}{suffix}")
                self.assertEqual(path.parent.as_posix(), "bin")


class StageTests(unittest.TestCase):
    def stage(self, built: Path, project: Path) -> None:
        result = subprocess.run([sys.executable, str(TOOLS / "stage_project.py"), "--bin", str(built),
                                 "--project", str(project)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_staging_adds_the_extension_and_keeps_the_others(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        folder = Path(temporary.name)
        built = folder / "bin"
        built.mkdir()
        for path in addon.library_files().values():
            (built / path.name).write_bytes(path.name.encode("utf-8"))
        project = folder / "project"
        (project / ".godot").mkdir(parents=True)
        (project / ".godot" / "extension_list.cfg").write_text("res://addons/other/other.gdextension\n",
                                                               encoding="utf-8")
        self.stage(built, project)
        listed = (project / ".godot" / "extension_list.cfg").read_text(encoding="utf-8").splitlines()
        self.assertEqual(listed, ["res://addons/other/other.gdextension", "res://addons/gubbins/gubbins.gdextension"])
        self.assertTrue((project / "addons" / "gubbins" / "gubbins.gdextension").is_file())

        self.stage(built, project)
        listed_again = (project / ".godot" / "extension_list.cfg").read_text(encoding="utf-8").splitlines()
        self.assertEqual(listed_again, listed)


class PackageTests(unittest.TestCase):
    def run_package(self, libraries: list[str], linked: str = "template_debug",
                    programs: list[str] | None = None) -> tuple[int, Path]:
        """Packages libraries of which those with `linked` in their name have the link's names."""
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        folder = Path(temporary.name)
        built = folder / "bin"
        built.mkdir()
        for name in libraries + (list(PROGRAM_NAMES) if programs is None else programs):
            link = b" ".join(package.LINK_NAMES) if linked in name else b""
            (built / name).write_bytes(name.encode("utf-8") + link)
        out = folder / "out" / "gubbins.zip"
        result = subprocess.run([sys.executable, str(TOOLS / "package.py"), "--bin", str(built), "--out", str(out)],
                                capture_output=True)
        return result.returncode, out

    def test_package_holds_every_library_under_one_top_folder(self) -> None:
        names = [path.name for path in addon.library_files().values()]
        code, out = self.run_package(names)
        self.assertEqual(code, 0)
        with zipfile.ZipFile(out) as archive:
            members = archive.namelist()
        self.assertTrue(all(member.startswith("addons/gubbins/") for member in members))
        for name in names + PROGRAM_NAMES + ["gubbins.gdextension", "LICENSE", "THIRD-PARTY-NOTICES.md"]:
            self.assertTrue(any(member.endswith("/" + name) for member in members), name)
        self.assertTrue(out.with_name("gubbins.zip.sha256").is_file())

    def test_package_records_each_librarys_hash_in_the_gdextension(self) -> None:
        libraries = addon.library_files()
        code, out = self.run_package([path.name for path in libraries.values()])
        self.assertEqual(code, 0)
        with zipfile.ZipFile(out) as archive:
            descriptor = archive.read("addons/gubbins/gubbins.gdextension").decode("utf-8")
            digests = {tag: hashlib.sha256(archive.read(f"addons/gubbins/{path}")).hexdigest()
                       for tag, path in libraries.items()}
        parser = configparser.ConfigParser()
        parser.read_string(descriptor)
        recorded = {tag: value.strip('"') for tag, value in parser[addon.BUILD_SECTION].items()}
        self.assertEqual(recorded, digests)

    def test_package_has_the_programs_with_the_right_to_run(self) -> None:
        code, out = self.run_package([path.name for path in addon.library_files().values()])
        self.assertEqual(code, 0)
        with zipfile.ZipFile(out) as archive:
            for name in PROGRAM_NAMES:
                member = archive.getinfo(f"addons/gubbins/bin/{name}")
                self.assertEqual((member.external_attr >> 16) & 0o777, 0o755, name)
                self.assertEqual(member.create_system, 3, name)

    def test_package_refuses_a_missing_program(self) -> None:
        names = [path.name for path in addon.library_files().values()]
        code, out = self.run_package(names, programs=PROGRAM_NAMES[:1])
        self.assertEqual(code, 1)
        self.assertFalse(out.exists())

    def test_package_refuses_a_missing_library(self) -> None:
        names = [path.name for path in addon.library_files().values()][1:]
        code, out = self.run_package(names)
        self.assertEqual(code, 1)
        self.assertFalse(out.exists())

    def test_package_refuses_a_release_library_with_the_link(self) -> None:
        names = [path.name for path in addon.library_files().values()]
        code, out = self.run_package(names, linked="template_")
        self.assertEqual(code, 1)
        self.assertFalse(out.exists())

    def test_package_refuses_when_the_links_names_are_in_no_library(self) -> None:
        names = [path.name for path in addon.library_files().values()]
        code, out = self.run_package(names, linked="nothing")
        self.assertEqual(code, 1)
        self.assertFalse(out.exists())


if __name__ == "__main__":
    unittest.main()
