"""Tests of tools/pr_policy.py, the decision behind the pull-request auto-close workflow."""

from __future__ import annotations

import json
import re
import subprocess
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import pr_policy  # noqa: E402

REPOSITORY = "owner/project"


class DecideTests(unittest.TestCase):
    def test_the_maintainers_pull_request_is_kept(self) -> None:
        for login in ["BootBlock", "bootblock"]:
            with self.subTest(login=login):
                self.assertEqual(pr_policy.decide(login, REPOSITORY), {"close": False, "comment": ""})

    def test_any_other_authors_pull_request_is_closed_with_a_pointer_to_issues(self) -> None:
        for login in ["someone", "dependabot[bot]", "BootBlock-fan", "bootblocks"]:
            with self.subTest(login=login):
                decision = pr_policy.decide(login, REPOSITORY)
                self.assertTrue(decision["close"])
                for template in ["bug_report.yml", "feature_request.yml", "performance_problem.yml"]:
                    self.assertIn(f"https://github.com/{REPOSITORY}/issues/new?template={template}",
                                  decision["comment"])

    def test_the_comment_links_only_issue_forms_that_exist(self) -> None:
        linked = re.findall(r"template=([A-Za-z0-9_.-]+)", pr_policy.COMMENT_TEMPLATE)
        self.assertTrue(linked)
        forms = TOOLS.parent / ".github" / "ISSUE_TEMPLATE"
        for template in linked:
            with self.subTest(template=template):
                self.assertTrue((forms / template).is_file())

    def test_command_line_prints_the_decision_as_json(self) -> None:
        result = subprocess.run([sys.executable, str(TOOLS / "pr_policy.py"), "--author", "someone",
                                 "--repository", REPOSITORY],
                                check=True, capture_output=True, text=True)
        self.assertTrue(json.loads(result.stdout)["close"])


if __name__ == "__main__":
    unittest.main()
