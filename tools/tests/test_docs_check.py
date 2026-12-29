"""Tests of the document check: each fault that it promises to find is planted in a copy of the texts and must be found."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import docs_check  # noqa: E402


class PlantedFaults(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.repository = docs_check.Repository(docs_check.ROOT)

    def faults_with(self, page: str, old: str, new: str) -> str:
        """The faults after `old` became `new` in `page`."""
        text = self.repository.pages[page]
        self.assertIn(old, text)
        self.repository.pages[page] = text.replace(old, new)
        try:
            return "\n".join(
                fault for check in (docs_check.link_faults, docs_check.name_faults, docs_check.skill_faults, docs_check.size_faults, docs_check.tool_faults) for fault in check(self.repository))
        finally:
            self.repository.pages[page] = text

    def without(self, target: str) -> docs_check.Repository:
        """The repository, where no page links to `target`."""
        repository = docs_check.Repository(docs_check.ROOT)
        repository.pages = {page: text.replace(target.rsplit("/", 1)[-1], "xr.md") for page, text in repository.pages.items()}
        return repository

    def test_links(self) -> None:
        self.assertIn("leads to no file", self.faults_with("README.md", "](docs/redline.md)", "](docs/redlin.md)"))
        self.assertIn("leads to no heading", self.faults_with("docs/first_steps.md", "README.md#quick-start)", "README.md#quick)"))
        self.assertIn("redline/SKILL.md: no page links to it", self.faults_with("docs/redline.md", "skills/redline/SKILL.md", "skills/pitwall/SKILL.md"))
        self.assertIn("docs/theme.md: no page links to it", "\n".join(docs_check.link_faults(self.without("docs/theme.md"))))

    def test_names(self) -> None:
        self.assertIn("there is no tools/redline_a.py", self.faults_with("docs/redline.md", "tools/redline_ab.py", "tools/redline_a.py"))
        self.assertIn("there is no setting gubbins/capture/hitch_most", self.faults_with("docs/hitches.md", "gubbins/capture/hitch_keep", "gubbins/capture/hitch_most"))
        self.assertIn("no page names the setting gubbins/capture/hitch_keep", self.faults_with("docs/hitches.md", "gubbins/capture/hitch_keep", "gubbins/capture/hitches"))
        self.assertIn("there is no rule GPU-FILL-009", self.faults_with("docs/core_rules.md", "GPU-FILL-001", "GPU-FILL-009"))
        self.assertIn("no program takes --run", self.faults_with("docs/benchmark.md", "--runs=", "--run="))
        self.assertIn("no program takes --run-count", self.faults_with("docs/benchmark.md", "--runs=", "--run-count="))

    def test_skills(self) -> None:
        self.assertIn("does not link to", self.faults_with("addons/gubbins/skills/redline/SKILL.md", "(guides/gpu.md)", "(guides/show.md)"))
        self.assertIn("no recorded answer", self.faults_with("addons/gubbins/skills/redline/guides/gpu.md", "Not measured: ", docs_check.UNRECORDED))

    def test_sizes(self) -> None:
        self.assertIn("gpu.md: it has", self.faults_with("addons/gubbins/skills/redline/guides/gpu.md", "# Find", "x" * docs_check.MOST_GUIDE_CHARACTERS))
        self.assertIn("the section What a hitch says has", self.faults_with("docs/hitches.md", "## What a hitch says\n", "## What a hitch says\n" + "x" * docs_check.MOST_SECTION_CHARACTERS))
        self.assertIn("does not have the section Baselines", self.faults_with("docs/benchmark.md", "](#baselines)", "](#run-it)"))
        self.assertIn("needs a section", self.faults_with("addons/gubbins/skills/redline/SKILL.md", "README.md#what-it-does", "docs/scopes.md"))

    def test_tools(self) -> None:
        self.assertIn("session has no parameter head_less", self.faults_with("docs/pitwall.md", "| `headless` |", "| `head_less` |"))
        self.assertIn("session takes headless", self.faults_with("docs/pitwall.md", "`headless`", "`head_less`"))
        self.assertIn("logs takes wait_s", self.faults_with("docs/pitwall.md", "| `wait_s` | Wait up to", "| | Wait up to"))
        self.assertIn("no section on the tool watch", self.faults_with("docs/pitwall.md", "## `watch`", "## `watches`"))


if __name__ == "__main__":
    unittest.main()
