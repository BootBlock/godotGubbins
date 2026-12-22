#!/usr/bin/env python3
"""Write the table of the engine's classes that the advisor's static read knows.

It reads godot-cpp's gdextension/extension_api-4-8.json, the suite's one API authority, and writes
src/modules/advisor/logic/engine_api_table.inc: every method name once, and each class with its base, its own methods
and what its members give: an object of a class, a built-in value, or an array of either. Run it again when the pinned API file changes, and commit the result.

Usage: make_engine_api.py
"""

from __future__ import annotations

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
API = ROOT / "extern" / "godot-cpp" / "gdextension" / "extension_api-4-8.json"
OUT = ROOT / "src" / "modules" / "advisor" / "logic" / "engine_api_table.inc"
WIDTH = 120
TAB = 4
ARRAY = "typedarray::"
NO_CLASS = 0xFFFF
# What a member gives that is no object of a class: engine_api.cpp reads the same places.
VALUE = 0xFFFE
ANYTHING = 0xFFFD


def methods_of(entry: dict) -> dict[str, dict]:
    """The methods of a class that a script calls: not the virtual ones, which it writes itself."""
    methods = {m["name"]: m for m in entry.get("methods", []) if not m["is_virtual"] and not m["name"].startswith("_")}
    if entry["name"] == "Object":
        # The file leaves it out.
        methods["free"] = {}
    return methods


def given_by(kind: str, places: dict[str, int], values: set[str]) -> tuple[int, bool] | None:
    """What the API's type `kind` is: the class of an object or the mark of a value, and whether it is an array of
    them. Nothing for `Variant`, for no result and for a type that the file does not name."""
    if kind.startswith(ARRAY):
        inner = given_by(kind.removeprefix(ARRAY), places, values)
        return (inner[0], True) if inner is not None and not inner[1] else (ANYTHING, True)
    if kind in places:
        return places[kind], False
    if kind in ("Array", "Dictionary"):
        return ANYTHING, True
    if kind in values:
        return VALUE, kind.startswith("Packed")
    return (VALUE, False) if kind.startswith(("enum::", "bitfield::")) else None


def results_of(entry: dict, places: dict[str, int], values: set[str]) -> list[tuple[str, int, bool]]:
    """Each method and property of a class whose result is known: its name, what it gives, whether it is an array."""
    found: dict[str, tuple[int, bool]] = {}

    def add(name: str, kind: str) -> None:
        given = given_by(kind, places, values)
        if given is not None:
            found[name] = given

    methods = methods_of(entry)
    for name, method in methods.items():
        add(name, method.get("return_value", {}).get("type", ""))
    for prop in entry.get("properties", []):
        # A property's own type may be a list of the classes the inspector offers: its getter names the one.
        getter = methods.get(prop.get("getter", ""), {})
        add(prop["name"], getter.get("return_value", {}).get("type", prop["type"]))
    return [(name, *found[name]) for name in sorted(found)]


def rows(items: list[str]) -> str:
    """The items, each with its comma, wrapped under one tab."""
    lines: list[str] = []
    line = ""
    for item in items:
        if line and TAB + len(line) + len(item) + 2 > WIDTH:
            lines.append(line)
            line = ""
        line += (" " if line else "") + item + ","
    lines.append(line)
    return "".join(f"\t{each}\n" for each in lines)


def table(api: dict) -> str:
    classes = sorted(api["classes"], key=lambda entry: entry["name"])
    places = {entry["name"]: place for place, entry in enumerate(classes)}
    values = {entry["name"] for entry in api["builtin_classes"]} - {"Nil"}
    names = sorted({name for entry in classes for name in methods_of(entry)})
    number = {name: index for index, name in enumerate(names)}
    own: list[str] = []
    results: list[str] = []
    described: list[str] = []
    for entry in classes:
        methods = sorted(number[name] for name in methods_of(entry))
        given = results_of(entry, places, values)
        base = places.get(entry.get("inherits", ""), NO_CLASS)
        described.append(f'{{ "{entry["name"]}", {base}, {len(own)}, {len(methods)}, {len(results)}, {len(given)} }}')
        own += [str(method) for method in methods]
        results += [f'{{ "{name}", {place}, {str(elements).lower()} }}' for name, place, elements in given]
    if max(len(names), len(own), len(results), len(classes)) >= ANYTHING:
        raise SystemExit("the table no longer fits 16-bit places")
    return (
        "// Made by tools/make_engine_api.py from godot-cpp's extension_api-4-8.json: do not edit.\n\n"
        "/// Every method that a class of the engine has, each name once, in order.\n"
        f"constexpr std::array<const char *, {len(names)}> METHODS{{\n" + rows([f'"{name}"' for name in names]) + "};\n\n"
        "/// Each class's own methods, one class after another, as places in `METHODS`, in order within a class.\n"
        f"constexpr std::array<std::uint16_t, {len(own)}> OWN_METHODS{{\n" + rows(own) + "};\n\n"
        "/// Each class's own methods and properties whose result is known, in order within a class.\n"
        f"constexpr std::array<Member, {len(results)}> MEMBERS{{ {{\n" + rows(results) + "} };\n\n"
        "/// The classes, in order: each with the place of its base, and where its methods and members are.\n"
        f"constexpr std::array<Class, {len(classes)}> CLASSES{{ {{\n" + rows(described) + "} };\n"
    )


def main() -> None:
    OUT.write_text(table(json.loads(API.read_text(encoding="utf-8"))), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
