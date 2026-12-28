#!/usr/bin/env python3
"""Refuses a launcher that could show the plain page of before.

Players only ever get Silver Dawn's dressed launcher: the wooden planks, the
pages on ribbons and their cards. The very first start, a setup needed again
(an update that changed the builder's files, a mod built again with changed
code, a damaged game library) and every page are drawn in that look; the old
plain full-window ImGui pages (the setup page of before, "Before you start
playing, the game is set up once for this computer.") must never come back.
This check reads the sources (no ROM is needed) and refuses:

  - a launcher whose look() can be null: it must return its own look_;
  - a Launcher::draw that does not draw the dressed launcher alone, or a
    window of its own (ImGui::Begin) in launcher.cpp outside draw_dressed;
  - a plain setup page (Launcher::draw_setup) or its flag (setup_), and the
    plain page's heading anywhere in the program's code;
  - a way to open the launcher (app::LauncherOpening) other than the three
    known ones, all of which open the dressed launcher: a new one is looked
    at here, and in tests/test_build_tools.cpp, before it is allowed.

Exit status 1 names every place refused and why.
"""

from __future__ import annotations

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# The ways the launcher opens (src/app/build_tools.h), each in the dressed
# launcher: the Play page (Launcher), the Play page with the setup's card
# (SetUpInLauncher), and the first start's cards (FirstSetup).
KNOWN_OPENINGS = ["Launcher", "SetUpInLauncher", "FirstSetup"]

# The heading of the plain setup page of before.
PLAIN_HEADING = "Before you start playing, the game is set up once for this computer."


def function_body(source: str, signature: str) -> str | None:
    """The body of the function whose definition starts with `signature`."""
    start = source.find(signature)
    if start < 0:
        return None
    brace = source.find("{", start)
    if brace < 0:
        return None
    depth = 0
    for i in range(brace, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                return source[brace + 1:i]
    return None


def strip_comments(source: str) -> str:
    source = re.sub(r"/\*.*?\*/", "", source, flags=re.S)
    return re.sub(r"//[^\n]*", "", source)


def problems(header: str, launcher: str, build_tools_h: str, others: dict[str, str]) -> list[str]:
    """What is refused in the launcher's sources, given as text."""
    found = []
    header, launcher, build_tools_h = strip_comments(header), strip_comments(launcher), strip_comments(build_tools_h)
    look = re.search(r"const\s+menu::Look\s*\*\s*look\(\)\s*const\s*\{([^}]*)\}", header)
    if look is None or look.group(1).strip() != "return &look_;":
        found.append("src/app/launcher.h: look() must return &look_, the launcher's own look, never null")
    draw = function_body(launcher, "void Launcher::draw(LauncherChoice& choice, bool& done)")
    if draw is None:
        found.append("src/app/launcher.cpp: Launcher::draw is not found")
    else:
        if "draw_dressed(choice, done);" not in draw:
            found.append("src/app/launcher.cpp: Launcher::draw must draw the dressed launcher (draw_dressed)")
        if "ImGui::Begin(" in draw or "return;" in draw.split("draw_dressed(choice, done);")[0]:
            found.append("src/app/launcher.cpp: Launcher::draw draws something other than the dressed launcher")
    outside = launcher
    start = launcher.find("void Launcher::draw_dressed(")
    dressed = function_body(launcher, "void Launcher::draw_dressed(")
    if dressed is not None:
        body = launcher.find(dressed, start)
        outside = launcher[:body] + launcher[body + len(dressed):]
    if len(re.findall(r"ImGui::Begin\(", outside)) > 0:
        found.append("src/app/launcher.cpp: a window of its own (ImGui::Begin) outside draw_dressed: a plain page")
    if re.search(r"\bLauncher::draw_setup\s*\(", launcher) or re.search(r"\bvoid\s+draw_setup\s*\(", header):
        found.append("src/app/launcher: a plain setup page (draw_setup); the setup is the Play page's card")
    if re.search(r"\bsetup_\b", header + launcher):
        found.append("src/app/launcher: the plain setup page's flag (setup_); the setup is the Play page's card")
    for path, text in sorted(others.items()):
        if PLAIN_HEADING in strip_comments(text):
            found.append(f"{path}: the plain setup page's heading is shown")
    enum = re.search(r"enum\s+class\s+LauncherOpening\s*\{([^}]*)\}", build_tools_h)
    values = [v.strip() for v in enum.group(1).split(",") if v.strip()] if enum else []
    if values != KNOWN_OPENINGS:
        found.append("src/app/build_tools.h: LauncherOpening is " + ", ".join(values or ["not found"]) +
                     "; every way to open the launcher must open the dressed one (" + ", ".join(KNOWN_OPENINGS) + ")")
    return found


def read(path: str) -> str:
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def main() -> int:
    others = {}
    for folder in ["src/app", "src/ui"]:
        for name in sorted(os.listdir(os.path.join(ROOT, folder))):
            if name.endswith((".cpp", ".h")):
                others[f"{folder}/{name}"] = read(f"{folder}/{name}")
    found = problems(read("src/app/launcher.h"), read("src/app/launcher.cpp"), read("src/app/build_tools.h"), others)
    for line in found:
        print(line)
    if found:
        print("Players only ever get the dressed launcher: see docs/DEVELOPMENT.md, The launcher's look.")
        return 1
    print("The launcher is dressed on every path.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
