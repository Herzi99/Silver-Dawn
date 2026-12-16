#!/usr/bin/env python3
"""Refuses game data in the repository.

Players bring their own ROM; nothing taken or made from it may be committed:
no ROM, no save, no extracted or translated code, no game library, no patch
(a Silver Dusk .xdelta carries the game's own bytes), no dumped textures,
sounds or models, and no packs painted or built on them. .gitignore keeps
these out by accident; this check also catches `git add -f`, a renamed file
and a file in a folder .gitignore does not know.

Checked are the files git tracks (or the paths given). Exit status 1 names
every file that is refused and why.
"""

from __future__ import annotations

import os
import subprocess
import sys

# A file larger than this is refused unless listed in LARGE_FILES: the
# repository's sources are small, game data is not.
SIZE_LIMIT = 3 * 1024 * 1024
LARGE_FILES = {
    "src/app/hardware_shaders.h",  # Compiled shaders, made by tools/shaders.
}

# Endings of files that are game data or made from it.
REFUSED_ENDINGS = {
    # ROMs and saves.
    ".nds", ".srl", ".dsi", ".ids", ".sav", ".dsv", ".duc", ".dss",
    # Patches against the ROM, and anything translated or built from it.
    ".xdelta", ".vcdiff", ".delta", ".ips", ".bps", ".ups",
    ".dll", ".so", ".dylib", ".scene",
    # Nintendo DS file formats: archives, models, textures, animations, sound.
    ".narc", ".carc", ".nsbmd", ".nsbtx", ".nsbca", ".nsbta", ".nsbtp", ".nsbma", ".nsbva",
    ".bmd0", ".btx0", ".bca0", ".nclr", ".ncgr", ".ncer", ".nanr", ".nscr",
    ".rlcn", ".rgcn", ".rnan", ".rcsn", ".sdat", ".sseq", ".sbnk", ".swar", ".swav", ".strm",
}

# Names of files extracted from a ROM.
REFUSED_NAMES = {"arm9.bin", "arm7.bin", "header.bin", "banner.bin", "fnt.bin", "fat.bin"}
REFUSED_PREFIXES = ("overlay9_", "overlay7_", "y9.bin", "y7.bin")

# Folders that hold what was dumped from the game or made on it.
REFUSED_FOLDERS = {
    "extracted", "romfs", "dumps", "textures", "texture-packs", "texture_packs",
    "model-packs", "models", "game", "saves",
}

NDS_LOGO_CRC = 0xCF56  # The header's CRC-16 of the Nintendo logo, at 0x15C.


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def looks_like_nds(head: bytes) -> bool:
    """A Nintendo DS cartridge header: the logo's CRC and the header's own."""
    if len(head) < 0x160:
        return False
    logo = int.from_bytes(head[0x15C:0x15E], "little")
    own = int.from_bytes(head[0x15E:0x160], "little")
    return logo == NDS_LOGO_CRC and own == crc16(head[:0x15E])


def why_refused(path: str, size: int, head: bytes) -> str | None:
    name = os.path.basename(path).lower()
    parts = [p.lower() for p in path.replace("\\", "/").split("/")[:-1]]
    ending = os.path.splitext(name)[1]
    if looks_like_nds(head):
        return "a Nintendo DS ROM (its header checks out)"
    if ending in REFUSED_ENDINGS:
        return f"a {ending} file: game data, or made from it"
    if name in REFUSED_NAMES or name.startswith(REFUSED_PREFIXES):
        return "a file extracted from a ROM"
    folder = next((p for p in parts if p in REFUSED_FOLDERS), None)
    if folder is not None and not parts[0] in {"src", "tests", "tools", "docs"}:
        return f"in a folder named {folder}/, where dumped or made game data goes"
    if size > SIZE_LIMIT and path not in LARGE_FILES:
        return f"{size // 1024} KB, larger than any source file should be"
    return None


def tracked_files() -> list[str]:
    out = subprocess.run(["git", "ls-files", "-z"], check=True, capture_output=True).stdout
    return [p for p in out.decode("utf-8").split("\0") if p]


def main(argv: list[str]) -> int:
    paths = argv[1:] or tracked_files()
    refused = []
    for path in paths:
        try:
            size = os.path.getsize(path)
            with open(path, "rb") as file:
                head = file.read(0x160)
        except OSError:
            continue  # Deleted in the working tree.
        reason = why_refused(path, size, head)
        if reason:
            refused.append((path, reason))
    for path, reason in refused:
        print(f"refused: {path}: {reason}")
    if refused:
        print(f"{len(refused)} file(s) must not be in the repository: game data stays on the player's PC.")
        return 1
    print(f"{len(paths)} file(s) checked: no game data.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
