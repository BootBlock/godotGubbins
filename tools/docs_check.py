#!/usr/bin/env python3
"""Check what the documents say against the repository, without the engine: the README, docs/, the skills for agents and the
short READMEs of the project.

The regressions it catches:
- a link or an anchor that leads nowhere, or a page and a guide that nothing links to;
- a path, a Project Setting, a rule or a command option that no longer exists, and a setting that no page names;
- a tool of Pitwall whose parameters are not those of its table in docs/pitwall.md;
- a text that grew past its budget, a long page with no list of its sections, a skill that leads to the whole of such a page, or an
  example with no recorded answer.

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
RULES = "docs/core_rules.md"
# An agent with one question should read one short text. So each text has a budget, a long page begins with a list of its sections, and
# a skill leads to a section of a page and not to the whole page. Before you raise a budget, divide the text.
MOST_README_CHARACTERS = 6_500
MOST_SKILL_CHARACTERS = 4_600
MOST_GUIDE_CHARACTERS = 6_700
MOST_PAGE_CHARACTERS = 17_000
MOST_SECTION_CHARACTERS = 6_500
MOST_DESCRIPTION_CHARACTERS = 1_024
# From this size on, a page needs the list.
LONG_PAGE_CHARACTERS = 6_000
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
    faults += [f"{RULES} does not name the rule {rule}" for rule in sorted(rules) if rule not in repository.pages[RULES]]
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
        linked = {f"{SKILLS}/{skill}/guides/{name}" for name in re.findall(r"\]\(guides/([\w-]+\.md)\)", text)}
        faults += [f"{start}: it does not link to {guide}" for guide in sorted(guides - linked)]
        for page in sorted(guides | {start}):
            if UNRECORDED in repository.pages[page]:
                faults.append(f"{page}: an example has no recorded answer")
    return faults


def sections(text: str) -> tuple[str, dict[str, str]]:
    """The start of a page, and the text of each section by its heading. A line in an example is no heading."""
    outside = FENCE.sub(lambda example: "\0" * len(example[0]), text)
    starts = [heading.start() for heading in re.finditer(r"^## ", outside, re.MULTILINE)] + [len(text)]
    parts = [text[start:end] for start, end in zip(starts, starts[1:])]
    return text[:starts[0]], {part.partition("\n")[0].removeprefix("## "): part for part in parts}


def size_faults(repository: Repository) -> list[str]:
    faults = []
    for page, text in repository.pages.items():
        most = (MOST_README_CHARACTERS if page == "README.md" else MOST_SKILL_CHARACTERS if page.endswith("/SKILL.md")
                else MOST_GUIDE_CHARACTERS if page.startswith(SKILLS) else MOST_PAGE_CHARACTERS)
        if len(text) > most:
            faults.append(f"{page}: it has {len(text)} characters, more than {most}")
        start, parts = sections(text)
        faults += [f"{page}: the section {heading} has {len(part)} characters, more than {MOST_SECTION_CHARACTERS}"
                   for heading, part in parts.items() if len(part) > MOST_SECTION_CHARACTERS]
        if page.startswith("docs/") and len(text) > LONG_PAGE_CHARACTERS and len(parts) > 1:
            faults += [f"{page}: its list at the start does not have the section {heading}"
                       for heading in parts if not any(f"](#{anchor})" in start for anchor in anchors(f"# {heading}"))]
        if page.startswith(SKILLS):
            faults += [f"{page}: the link to {link} needs a section" for link in LINK.findall(FENCE.sub("", text))
                       if link.startswith(WEB) and len(repository.pages.get(link.removeprefix(WEB), "")) > LONG_PAGE_CHARACTERS and not link.endswith(REFERENCE)]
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
    return link_faults(repository) + name_faults(repository) + skill_faults(repository) + size_faults(repository) + tool_faults(repository)


def main() -> int:
    faults = faults_of()
    for fault in faults:
        print("FAILED " + fault)
    print(f"{len(faults)} fault(s) in the documents." if faults else "The documents fit the repository.")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
