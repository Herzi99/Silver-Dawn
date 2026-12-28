#!/usr/bin/env python3
"""The same code in the European and the American release of the game.

The European (BO5P) and the American release (BO5E) are the same program
built twice: the same functions in the same order, but a few bytes shorter
in places in the American one (src/game/release.h), so most code lies a
little lower there. A place in one release's code is found in the other's
by its bytes: the instructions from that place on, compared with those near
the same place in the other release, give the one where (nearly) all of them
are the same. Not all: a call or a constant that points elsewhere in the
program has moved by another amount than the code around it.

Used by the developers' tools only (harvest_entries.py, compare_releases.py),
with the program code of both ROMs as `--extract-code` writes it. Nothing
here, and nothing it reads, goes into the repository or the game library.
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "translator"))
import translate_game  # noqa: E402

# The bytes compared from a place on, and how far from the same offset the
# other release's code may lie (the largest shift between them is 0x1A0).
COMPARED = 48
FARTHEST = 0x800
# The share of 16-bit units that must be the same.
LEAST_SAME = 0.8
# Short pieces searched for exactly, at these offsets from the place, to find
# the candidates quickly (one of them is free of calls and constants).
NEEDLE = 8
NEEDLE_AT = (0, 8, 16, 24, 32)
# Bytes before and after the place compared when it matches as well in
# several places.
AROUND = 512


def same_units(a: bytes, a_at: int, b: bytes, b_at: int, length: int = COMPARED) -> tuple:
    """(units the same, units compared) of 16 bits each, from a_at in a and b_at in b."""
    same = total = 0
    for k in range(0, length, 2):
        if a_at + k + 2 > len(a) or b_at + k < 0 or b_at + k + 2 > len(b):
            break
        total += 1
        same += a[a_at + k:a_at + k + 2] == b[b_at + k:b_at + k + 2]
    return same, total


def match_offset(src: bytes, offset: int, dst: bytes, guess: int = 0, step: int = 2) -> int | None:
    """The offset in dst of the code at `offset` in src, or None.

    `guess` is the expected difference (dst offset - src offset), as found for
    a place nearby: the place there is taken when it matches well, else the
    best match within FARTHEST of the same offset, the nearest to the guess
    if several are as good.
    """
    same, total = same_units(src, offset, dst, offset + guess)
    if total and same >= total - 1:
        return offset + guess
    low, high = max(0, offset - FARTHEST), min(len(dst), offset + FARTHEST + COMPARED)
    candidates = set()
    for at in NEEDLE_AT:
        needle = src[offset + at:offset + at + NEEDLE]
        if len(needle) < NEEDLE:
            break
        pos = dst.find(needle, low, high)
        while pos != -1:
            if (pos - at) % step == 0:
                candidates.add(pos - at)
            pos = dst.find(needle, pos + 1, high)
    scored = []
    for candidate in candidates:
        same, total = same_units(src, offset, dst, candidate)
        if total and same >= LEAST_SAME * total:
            scored.append((same, candidate))
    if not scored:
        return None
    if len(scored) == 1:
        return scored[0][1]

    # Code that repeats (a table of jumps elsewhere, say) matches nearly as
    # well in several places: then the code around it decides, and only then
    # the distance from the guess.
    def around(candidate: int) -> int:
        start = max(0, offset - AROUND, offset - candidate)
        return same_units(src, start, dst, start + candidate - offset, 2 * AROUND + COMPARED)[0]

    return max(scored, key=lambda sc: (around(sc[1]), sc[0], -abs(sc[1] - offset - guess)))[1]


class Code:
    """One release's program code: its modules as the translator plans them."""

    def __init__(self, folder: Path):
        self.modules = {m["name"]: m for m in translate_game.plan_modules(Path(folder), known=None)}
        self.release = translate_game.read_manifest(Path(folder) / "manifest.txt").get("game")

    def place(self, address: int, thumb: bool, module: str | None = None):
        """[(module, region index, offset)] of every module whose memory holds address."""
        out = []
        for name, m in self.modules.items():
            if module is not None and name != module:
                continue
            for index, (_, start, data) in enumerate(m["regions"]):
                if 0 <= address - start <= len(data) - (2 if thumb else 4):
                    out.append((name, index, address - start))
        return out


class Matcher:
    """Places of one release's code in another's, module by module."""

    def __init__(self, src: Code, dst: Code):
        self.src, self.dst = src, dst
        self.guess = {}

    def find(self, address: int, thumb: bool, module: str | None = None) -> list:
        """[(module, address in dst)] for each module of src that holds the address
        and whose code there is found in the same module of dst."""
        out = []
        for name, index, offset in self.src.place(address, thumb, module):
            other = self.dst.modules.get(name)
            if other is None or index >= len(other["regions"]):
                continue
            src_data = self.src.modules[name]["regions"][index][2]
            _, dst_start, dst_data = other["regions"][index]
            key = (name, index)
            found = match_offset(src_data, offset, dst_data, self.guess.get(key, 0), 2 if thumb else 4)
            if found is not None:
                self.guess[key] = found - offset
                out.append((name, dst_start + found))
        return out


def module_word(name: str) -> str:
    """A module's name as known_entries.txt writes it (translate_game.module_name)."""
    return name if name in ("arm9", "bios9") else str(int(name.rsplit("_", 1)[1]))


def module_list(names: list) -> str:
    """Modules as known_entries.txt names them, runs of overlays as ranges."""
    words, numbers = [], []
    for name in names:
        word = module_word(name)
        if word.isdigit():
            numbers.append(int(word))
        else:
            words.append(word)
    numbers.sort()
    runs = []
    for n in numbers:
        if runs and n == runs[-1][1] + 1:
            runs[-1][1] = n
        else:
            runs.append([n, n])
    words += [f"{a}" if a == b else f"{a}-{b}" for a, b in runs]
    return ",".join(words)


def entry_lines(address: int, thumb: bool, here: Matcher, back: Matcher, european: bool) -> list:
    """The lines of known_entries.txt for a place of here.src's release.

    The translator gives a known entry to every module whose memory holds
    its address (or to those its line names, in=...). Overlays that share
    memory can hold the same code at other places in the other release: the
    place is looked for in each module, and each place found (and found back
    at the address) makes a line. One line for every module is enough where
    the place is found at one address in all of them; else each line names
    its modules, and a module where the place is not found (its bytes there
    are not the code the game was seen to run) gets it in neither release.
    [] when it is found in no module.
    """
    groups, holders = {}, 0
    for name, _, offset in here.src.place(address, thumb):
        if not thumb and offset % 4:
            continue
        holders += 1
        found = here.find(address, thumb, module=name)
        if found and any(a == address for _, a in back.find(found[0][1], thumb, module=name)):
            groups.setdefault(found[0][1], []).append(name)
    if not groups:
        return []
    kind = "thumb" if thumb else "arm"
    every = len(groups) == 1 and len(next(iter(groups.values()))) == holders
    lines = []
    for other in sorted(groups):
        pair = (address, other) if european else (other, address)
        line = f"{pair[0]:#010x} {pair[1]:#010x} {kind}"
        if not every:
            line += " in=" + module_list(groups[other])
        lines.append(line)
    return lines
