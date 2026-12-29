#!/usr/bin/env python3
"""Check what the documents say against the repository, without the engine: the README, docs/, the skills for agents and the
short READMEs of the project.

The regressions it catches:
- a link or an anchor that leads nowhere, or a page and a guide that nothing links to;
- a path, a Project Setting, a rule or a command option that no longer exists, and a setting that no page names;
- a tool of Pitwall whose parameters are not those of its table in docs/pitwall.md;
- a guide that grew past its limit, or an example with no recorded answer.

project/tests/check_docs.gd checks the names of the classes and their members, with the engine. pitwall_guides_check.py and
redline_guides_check.py run the examples.

Usage: docs_check.py
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WEB = "https://github.com/BootBlock/godotGubbins/blob/main/"
HOME = "https://github.com/BootBlock/godotGubbins#"
SKILLS = "addons/gubbins/skills"
REFERENCE = "docs/pitwall.md"
# The skill is read in every conversation that uses it, and the tool `guide` gives each page in one answer.
MOST_SKILL_LINES = 120
MOST_GUIDE_CHARACTERS = 8_000
MOST_REFERENCE_CHARACTERS = 16_000
MOST_DESCRIPTION_CHARACTERS = 1_024
UNRECORDED = "<record>"

FENCE = re.compile(r"^ *(`{3,}).*?^ *\1$", re.MULTILINE | re.DOTALL)
LINK = re.compile(r"\]\(([^)\s]+)\)")
HEADING = re.compile(r"^#+ +(.+)$", re.MULTILINE)
CODE = re.compile(r"`([^`\n]+)`")
# A path of the repository. A text that has <name>, * or … in it is a pattern and no path.
PATH = re.compile(r"(?<![\w/.<>-])((?:addons/gubbins|docs|project|src|tests|tools|cmake)/[\w./-]*\w)(?![\w<*…/])")
SETTING = re.compile(r"(?<![\w/])gubbins/[a-z_]+/[a-z_]+(?:/[a-z_]+)?\b(?![/<.*-])")
RULE = re.compile(r"\b(?:CPU|GPU|MEM|PHYS|XR)-[A-Z]+-\d{3}\b")
OPTION = re.compile(r"(?<![\w-])--[a-z][a-z-]+\b")
# What the project does not have, and other programs do.
OPTIONS_OF_OTHERS = {
    "--build", "--init", "--output-on-failure", "--parallel", "--recurse-submodules", "--test-dir",  # CMake, CTest, git
    "--headless", "--import", "--path", "--script", "--gpu-profile", "--rendering-method", "--xr-mode",  # Godot
}
# Folders that a build or a run makes.
MADE = ("project/addons/", "addons/gubbins/bin", "project/calibration/bin", "project/override.cfg")


def tracked(root: Path) -> list[str]:
    """The files of the repository, new ones too, and none that git ignores."""
    listed = subprocess.run(["git", "-C", str(root), "ls-files", "--cached", "--others", "--exclude-standard"], capture_output=True, encoding="utf-8", check=True)
    return sorted({line for line in listed.stdout.splitlines() if (root / line).is_file()})


def anchors(text: str) -> set[str]:
    """The anchors that GitHub gives the headings of a page."""
    found: set[str] = set()
    for heading in HEADING.findall(FENCE.sub("", text)):
        heading = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", heading).strip().lower()
        name = re.sub(r"[^\w\- ]", "", heading).replace(" ", "-")
        number, one = 0, name
        while one in found:
            number += 1
            one = f"{name}-{number}"
        found.add(one)
    return found


class Repository:
    """The texts that the checks read, each read once."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.files = tracked(root)
        self.folders = {parent.as_posix() for file in self.files for parent in Path(file).parents}
        self.pages = {file: self.read(file) for file in self.files
                      if file == "README.md" or file.startswith(("docs/", SKILLS)) and file.endswith(".md") or file.startswith("project/") and file.endswith("README.md")}
        self.source = "\n".join(self.read(file) for file in self.files
                                if file.endswith((".py", ".gd", ".cpp", ".h", ".txt", ".cmake", ".tres", ".yml"))
                                and not file.endswith(("docs_check.py", ".inc")))

    def read(self, file: str) -> str:
        return (self.root / file).read_text(encoding="utf-8", errors="replace")


def link_faults(repository: Repository) -> list[str]:
    faults = []
    linked: set[str] = set()
    for page, text in repository.pages.items():
        for link in LINK.findall(FENCE.sub("", text)):
            if link.startswith(HOME):
                target, anchor = "README.md", link.removeprefix(HOME)
            else:
                target, _, anchor = link.removeprefix(WEB).partition("#")
                if "://" in target:
                    continue
                if not link.startswith(WEB):
                    whole = (repository.root / page).parent / target if target else repository.root / page
                    try:
                        target = whole.resolve().relative_to(repository.root.resolve()).as_posix()
                    except ValueError:
                        faults.append(f"{page}: the link {link} leaves the repository")
                        continue
            if target not in repository.files and target not in repository.folders:
                faults.append(f"{page}: the link {link} leads to no file")
            elif anchor and anchor not in anchors(repository.pages.get(target) or repository.read(target)):
                faults.append(f"{page}: the link {link} leads to no heading")
            if target != page:
                linked.add(target)
    return faults + [f"{page}: no page links to it" for page in repository.pages if page not in linked and page.startswith(("docs/", SKILLS)) and "/guides/" not in page]


def name_faults(repository: Repository) -> list[str]:
    settings = set(re.findall(r'"(gubbins/[a-z_/]*[a-z_])"', repository.source))
    settings |= {f"gubbins/modules/{module}/enabled" for module in modules(repository)}
    rules = set(re.findall(r'^id = "([A-Z]+-[A-Z]+-\d{3})"', "\n".join(repository.read(file) for file in repository.files if file.startswith("addons/gubbins/rules/")), re.MULTILINE))
    # The benchmark's script lists its options without the two dashes.
    listed = re.search(r"KNOWN_ARGUMENTS.*?\]", repository.read("addons/gubbins/benchmark/runner.gd"), re.DOTALL)
    options = set(OPTION.findall(repository.source)) | {f"--{name}" for name in re.findall(r'"([a-z-]+)"', listed[0] if listed else "")}
    options |= {f"--{name}" for name in re.findall(r'\bhas\("([a-z-]+)"\)', repository.source)}
    # The scripts in the guides take some of their own.
    options |= {name for text in repository.pages.values() for name in re.findall(r'\bhas\("(--[a-z-]+)"\)', text)}
    faults = []
    for page, text in repository.pages.items():
        for path in sorted(set(PATH.findall(text))):
            made = path.startswith(MADE) or "." not in path.rsplit("/", 1)[-1] and path in repository.folders
            if not made and path not in repository.files and path not in repository.folders:
                faults.append(f"{page}: there is no {path}")
        faults += [f"{page}: there is no setting {name}" for name in sorted(set(SETTING.findall(text)) - settings)]
        # A page may show a rule of a game. Its name is in an example, and nowhere else.
        faults += [f"{page}: there is no rule {rule}" for rule in sorted(set(RULE.findall(FENCE.sub("", text))) - rules) if "EXAMPLE" not in rule]
        faults += [f"{page}: no program takes {option}" for option in sorted(set(OPTION.findall(text)) - OPTIONS_OF_OTHERS - options)]
    named = "\n".join(repository.pages.values())
    faults += [f"no page names the setting {name}" for name in sorted(settings) if name not in named and name.count("/") > 1 and "/modules/" not in name]
    faults += [f"docs/diagnose.md does not name the rule {rule}" for rule in sorted(rules) if rule not in repository.pages["docs/diagnose.md"]]
    return faults


def modules(repository: Repository) -> list[str]:
    return sorted({file.split("/")[2] for file in repository.files if file.startswith("src/modules/") and file.count("/") > 2})


def skill_faults(repository: Repository) -> list[str]:
    faults = []
    for skill in sorted({file.split("/")[3] for file in repository.files if file.startswith(SKILLS)}):
        start = f"{SKILLS}/{skill}/SKILL.md"
        guides = {file for file in repository.files if file.startswith(f"{SKILLS}/{skill}/guides/")}
        text = repository.pages.get(start, "")
        header = re.match(r"\A---\nname: (.+)\ndescription: (.+)\n---\n", text)
        if header is None or header[1] != skill or len(header[2]) > MOST_DESCRIPTION_CHARACTERS:
            faults.append(f"{start}: it needs a header with its folder's name and a description of at most {MOST_DESCRIPTION_CHARACTERS} characters")
        if text.count("\n") > MOST_SKILL_LINES:
            faults.append(f"{start}: it has more than {MOST_SKILL_LINES} lines")
        linked = {f"{SKILLS}/{skill}/guides/{name}" for name in re.findall(r"\]\(guides/([\w-]+\.md)\)", text)}
        faults += [f"{start}: it does not link to {guide}" for guide in sorted(guides - linked)]
        for page in sorted(guides | {start}):
            if len(repository.pages[page]) > MOST_GUIDE_CHARACTERS:
                faults.append(f"{page}: it has more than {MOST_GUIDE_CHARACTERS} characters")
            if UNRECORDED in repository.pages[page]:
                faults.append(f"{page}: an example has no recorded answer")
    if len(repository.pages[REFERENCE]) > MOST_REFERENCE_CHARACTERS:
        faults.append(f"{REFERENCE}: it has more than {MOST_REFERENCE_CHARACTERS} characters")
    return faults


def tool_faults(repository: Repository) -> list[str]:
    """The parameters that each tool of Pitwall takes, against the table of its section in the reference."""
    definitions = "".join(re.findall(r'R"\((.*?)\)"', repository.read("src/pitwall/tool_definitions.h")))
    reference = repository.pages[REFERENCE]
    faults = []
    tools = re.split(r'\{"name":"', definitions)[1:]
    if len(tools) < 6:
        return ["src/pitwall/tool_definitions.h: its tools were not found"]
    # A parameter that several tools take is in the section on the sizes.
    shared = re.search(r"^## Sizes$(.*?)(?=^## |\Z)", reference, re.MULTILINE | re.DOTALL)
    if shared is None:
        return [f"{REFERENCE}: there is no section on the sizes"]
    given: dict[str, set[str]] = {}
    not_parameters = {"inputSchema", "items"}
    for tool in tools:
        name, _, schema = tool.partition('"')
        given.setdefault(name, set()).update(set(re.findall(r'"(\w+)":\{"(?:type|enum|description)"', schema)) - not_parameters)
    for name, parameters in given.items():
        section = re.search(rf"^## `{name}`$(.*?)(?=^## |\Z)", reference, re.MULTILINE | re.DOTALL)
        if section is None:
            faults.append(f"{REFERENCE}: there is no section on the tool {name}")
            continue
        rows = {one for row in re.findall(r"^\| ((?:`\w+`(?:, )?)+) \|", section[1].split("| State |")[0], re.MULTILINE) for one in CODE.findall(row)}
        in_text = set(CODE.findall(section[1] + shared[1]))
        faults += [f"{REFERENCE}: {name} has no parameter {one}" for one in sorted(rows - parameters)]
        faults += [f"{REFERENCE}: {name} takes {one}, which its section does not name" for one in sorted(parameters - rows - in_text)]
    return faults


def faults_of(root: Path = ROOT) -> list[str]:
    repository = Repository(root)
    return link_faults(repository) + name_faults(repository) + skill_faults(repository) + tool_faults(repository)


def main() -> int:
    faults = faults_of()
    for fault in faults:
        print("FAILED " + fault)
    print(f"{len(faults)} fault(s) in the documents." if faults else "The documents fit the repository.")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
