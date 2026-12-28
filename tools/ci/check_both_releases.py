#!/usr/bin/env python3
"""Refuses a Silver Dawn feature that works with one release of the game only.

Every feature that reads or changes the game's memory or code must work with
the European release (game code BO5P) and with the American one (BO5E). Their
programs are the same code at slightly other addresses, so each feature keeps
a table of each release (src/game/release.h and the feature's own kEurope and
kUsa). This check reads the sources (no ROM is needed) and refuses:

  - a table kEurope... { ... } without a kUsa... { ... } in the same file, or
    one with another number of addresses, or an address 0 in either;
  - a pair of constants ...Europe = A, ...Usa = B where one is missing, and a
    choice `release == Release::Europe ? A : B` with no American value;
  - an American address that is not the European one moved by one of the
    amounts the American program is shorter by (KNOWN_SHIFTS): a typing
    mistake, or an address that was not looked up in the American game;
  - an address in main memory written into a feature (src/game, src/app,
    src/ui) outside such tables, pairs and choices: it would be one
    release's;
  - a line that asks for the European release alone (Release::Europe or the
    game code "BO5P") without the American one on it, unless the line (or the
    one before it) says why with a comment `both-releases: <reason>`.

Exit status 1 names every place refused and why.
"""

from __future__ import annotations

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# How much lower the American release has what the European has: its ARM9
# program is 0xC0 bytes shorter, overlay 0 (the field) is loaded 0xC0 lower
# and its code before some functions 0xCC, before its data 0xE0 (0x1A0 in
# all after it), and a battle's overlay 0xE0.
KNOWN_SHIFTS = {0x0, 0xC0, 0xCC, 0xE0, 0x1A0}

TABLE = re.compile(r"\bk(Europe|Usa)(\w*)\s*\{(.*?)\};", re.S)
PAIR = re.compile(r"\b(\w*)Europe(\w*)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(\w*)Usa(\w*)\s*=\s*(0x[0-9A-Fa-f]+|\d+)")
ALONE = re.compile(r"\b(\w*)Europe(\w*)\s*=\s*(0x[0-9A-Fa-f]+)\s*;")
CHOICE = re.compile(r"Release::Europe\s*\?\s*(0x[0-9A-Fa-f]+|\d+)\s*:\s*(0x[0-9A-Fa-f]+|\d+)")
HEX = re.compile(r"\b0x[0-9A-Fa-f]{8}\b")
MARK = "both-releases:"

# Lines that ask for the European release alone on purpose, by file and a
# piece of the line, with why. Keep this short: a new feature belongs in
# both releases' tables instead.
ALLOWED = {
    ("src/app/build_tools.cpp", 'game_code == "BO5P" && size == kReleaseRomSize'):
        "the untrimmed European ROM is the base of the European Silver Dusk patches; the American base is "
        "checked by the patches of its own (mods, branch us-mods)",
    ("src/app/build_tools.h", 'std::string_view game_code = "BO5P"'):
        "a default for a directory of the program, which has no game code",
    ("src/app/main.cpp", 'std::string game_code = "BO5P";'):
        "a directory of the program has no game code",
    # A mod without a game library of its own borrows the release's
    # (translated) one; the release's code is kept for that. The American
    # release's mods are the work of the branch us-mods.
    ("src/app/build_tools.cpp", 'if (game_code != "BO5P") return {};'): "mods borrow the release's game library",
    ("src/app/launcher.cpp", 'game_code_ != "BO5P"'): "mods borrow the release's game library",
    ("src/app/launcher.cpp", 'game.game_code != "BO5P"'): "mods borrow the release's game library",
    ("src/app/main.cpp", 'game_code == "BO5P") {'): "mods borrow the release's game library",
}


def number(text: str) -> int:
    return int(text, 0)


def shift_problem(europe: int, usa: int) -> str | None:
    if europe == 0 or usa == 0:
        return "an address 0"
    # Only main-memory addresses and offsets into the program are compared;
    # other words (instructions, texture words) must be the same.
    if 0x02000000 <= europe < 0x02400000 or europe < 0x01000000:
        if europe - usa not in KNOWN_SHIFTS:
            return f"the American {usa:#x} is not the European {europe:#x} moved by a known amount"
    elif europe != usa:
        return f"{europe:#x} and {usa:#x} differ, and are not addresses"
    return None


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def check_text(path: str, text: str) -> list[str]:
    path = path.replace("\\", "/")
    problems: list[str] = []
    code = strip_comments(text)
    tables = {"Europe": [], "Usa": []}
    for m in TABLE.finditer(code):
        tables[m.group(1)].append((m.group(2), HEX.findall(m.group(3)), code[: m.start()].count("\n") + 1))
    usa_by_name = {name: (values, line) for name, values, line in tables["Usa"]}
    for name, values, line in tables["Europe"]:
        if name not in usa_by_name:
            problems.append(f"{path}:{line}: kEurope{name} has no kUsa{name}")
            continue
        usa, _ = usa_by_name[name]
        if len(usa) != len(values):
            problems.append(f"{path}:{line}: kEurope{name} has {len(values)} addresses, kUsa{name} {len(usa)}")
            continue
        for i, (e, u) in enumerate(zip(values, usa)):
            if problem := shift_problem(number(e), number(u)):
                problems.append(f"{path}:{line}: kEurope{name} / kUsa{name}, address {i + 1}: {problem}")
    europe_names = {name for name, _, _ in tables["Europe"]}
    for name, _, line in tables["Usa"]:
        if name not in europe_names:
            problems.append(f"{path}:{line}: kUsa{name} has no kEurope{name}")
    for m in PAIR.finditer(code):
        line = code[: m.start()].count("\n") + 1
        if (m.group(1), m.group(2)) != (m.group(4), m.group(5)):
            problems.append(f"{path}:{line}: {m.group(1)}Europe{m.group(2)} paired with {m.group(4)}Usa{m.group(5)}")
        if problem := shift_problem(number(m.group(3)), number(m.group(6))):
            problems.append(f"{path}:{line}: {m.group(1)}Europe{m.group(2)}: {problem}")
    for m in ALONE.finditer(code):
        line = code[: m.start()].count("\n") + 1
        name = f"{m.group(1)}Usa{m.group(2)}"
        if not re.search(r"\b" + name + r"\b", code):
            problems.append(f"{path}:{line}: {m.group(1)}Europe{m.group(2)} has no {name}")
    for m in CHOICE.finditer(code):
        line = code[: m.start()].count("\n") + 1
        if problem := shift_problem(number(m.group(1)), number(m.group(2))):
            problems.append(f"{path}:{line}: a choice by release: {problem}")
    # An address of the game's main memory outside the tables: one
    # release's. Round ones (the memory's bounds) are not the game's.
    if path.replace(os.sep, "/").startswith(("src/game/", "src/app/", "src/ui/")):
        covered = [m.span() for r in (TABLE, PAIR, CHOICE) for m in r.finditer(code)]
        for m in HEX.finditer(code):
            value = number(m.group(0))
            if not 0x02000000 <= value < 0x02400000 or value & 0xFFFF == 0:
                continue
            if any(a <= m.start() < b for a, b in covered):
                continue
            line = code[: m.start()].count("\n") + 1
            if MARK in text.split("\n")[line - 1] or (line > 1 and MARK in text.split("\n")[line - 2]):
                continue
            problems.append(f"{path}:{line}: the game's address {m.group(0)} outside a table of both releases "
                            "(put it in src/game/release.h or the feature's kEurope and kUsa)")
    # A line for the European release alone.
    lines = text.split("\n")
    code_lines = code.split("\n")
    for i, line in enumerate(code_lines):
        europe = "Release::Europe" in line or '"BO5P"' in line
        if not europe:
            continue
        if "Release::Usa" in line or '"BO5E"' in line or "for_release(" in line:
            continue
        if MARK in lines[i] or (i > 0 and MARK in lines[i - 1]):
            continue
        if CHOICE.search(line):  # Both values given (checked above).
            continue
        if any(path == p and piece in line for (p, piece) in ALLOWED):
            continue
        # The American release on the line before or after: a choice over
        # two lines, or a list of both.
        near = code_lines[max(0, i - 1): i + 2]
        if any("Release::Usa" in n or '"BO5E"' in n for n in near):
            continue
        problems.append(f"{path}:{i + 1}: the European release alone: {lines[i].strip()} "
                        f"(add the American release, or say why with a `{MARK}` comment)")
    return problems


def source_files(root: str) -> list[str]:
    out = []
    for folder in ("src",):
        for dirpath, _, files in os.walk(os.path.join(root, folder)):
            for name in files:
                if name.endswith((".h", ".cpp")):
                    out.append(os.path.join(dirpath, name))
    return sorted(out)


def main(argv: list[str]) -> int:
    files = argv[1:] or source_files(ROOT)
    problems: list[str] = []
    for path in files:
        with open(path, encoding="utf-8") as f:
            problems += check_text(os.path.relpath(path, ROOT), f.read())
    for p in problems:
        print(p)
    if problems:
        print(f"{len(problems)} place(s) work with one release only: every feature must work with the European "
              "(BO5P) and the American (BO5E) release.")
        return 1
    print(f"{len(files)} files: every feature has the European and the American release.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
