#!/usr/bin/env python3
"""Decide what happens to a pull request: godotGubbins takes issues, not outside code.

Prints a JSON object {"close": bool, "comment": str}. The workflow
.github/workflows/close-pull-requests.yml acts on it; the decision lives here so it is tested.
"""

from __future__ import annotations

import argparse
import json
import sys

MAINTAINERS = frozenset({"bootblock"})

COMMENT_TEMPLATE = """Thank you for taking the time to open this pull request.

godotGubbins does not take code contributions: every change is written by its maintainer, which \
keeps the design and the licence simple. Your idea is still very welcome, as an issue:

- [Report a bug]({issues}/new?template=bug_report.yml)
- [Request a feature]({issues}/new?template=feature_request.yml)
- [Report a performance problem]({issues}/new?template=performance_problem.yml)

Please describe what you need there (you can link this pull request), and it will be looked at. \
This pull request is closed automatically. See CONTRIBUTING.md for more."""


def decide(author: str, repository: str) -> dict[str, object]:
    """Keep the maintainer's pull request; close any other with a pointer to the issue forms of
    `repository` ("owner/name")."""
    if author.lower() in MAINTAINERS:
        return {"close": False, "comment": ""}
    issues = f"https://github.com/{repository}/issues"
    return {"close": True, "comment": COMMENT_TEMPLATE.format(issues=issues)}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--author", required=True, help="the login of the pull request's author")
    parser.add_argument("--repository", required=True, help="owner/name of the repository")
    options = parser.parse_args(argv)
    print(json.dumps(decide(options.author, options.repository)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
