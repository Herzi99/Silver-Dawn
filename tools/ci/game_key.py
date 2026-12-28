#!/usr/bin/env python3
"""The game key: which built games (game libraries) a Silver Dawn program uses.

A game library is built on the player's computer from their ROM and is used
only by a program with the same game key (`silver-dawn --game-key`). The key
is made by CMakeLists.txt (BD_GAME_KEY) from what the library depends on;
this script makes the same key from a source tree or from a commit, for the
tests and for src/runtime/earlier_game_keys.h:

  - the translator's files (tools/translator), but its README and
    check_runtime_header.py;
  - the runtime files that are compiled into the library (src/runtime:
    ds_cpu.h, translated_table.h, game_library.h, game_library_glue.cpp);
  - the builder's LIBRARY_REVISION (tools/gamebuilder/build_game.py), not the
    rest of the builder's script;

each file with its lines ended in LF, so that a checkout on Windows has the
same key.

Before, the key was made from every file of tools/gamebuilder and
tools/translator and those runtime files, byte for byte (`--earlier`): a
change to the builder's messages made every player build the game again, and
a Windows checkout (lines ended in CR LF) had a key of its own.

  python3 tools/ci/game_key.py                 the key of this source tree
  python3 tools/ci/game_key.py --ref v0.1.0-pre.469 [--earlier] [--crlf]
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RUNTIME = ["src/runtime/ds_cpu.h", "src/runtime/translated_table.h", "src/runtime/game_library.h",
           "src/runtime/game_library_glue.cpp"]
LEFT_OUT = re.compile(r"(/__pycache__/|\.pyc$|/README\.md$|/check_runtime_header\.py$)")
REVISION = re.compile(r"^LIBRARY_REVISION = ([0-9]+)$", re.M)


def lf(data: bytes) -> bytes:
    return data.replace(b"\r\n", b"\n")


def key_of(files: dict, revision_before: int | None = None) -> str:
    """The key of now, of files by their paths (from the source tree's top).
    `revision_before`: the LIBRARY_REVISION of a commit made before there
    was one (the libraries were compiled as with revision 1 then)."""
    names = sorted([n for n in files if n.startswith("tools/translator/") and not LEFT_OUT.search(n)] +
                   [n for n in RUNTIME if n in files])
    listing = "".join(f"{n} {hashlib.sha256(lf(files[n])).hexdigest()}\n" for n in names)
    found = REVISION.search(lf(files.get("tools/gamebuilder/build_game.py", b"")).decode("utf-8", "replace"))
    if found is None and revision_before is not None:
        listing += f"library revision {revision_before}\n"
        return hashlib.sha256(listing.encode()).hexdigest()[:16]
    if found is None:
        raise ValueError("tools/gamebuilder/build_game.py has no LIBRARY_REVISION = <number> line")
    listing += f"library revision {found.group(1)}\n"
    return hashlib.sha256(listing.encode()).hexdigest()[:16]


def earlier_key_of(files: dict, crlf: bool = False) -> str:
    """The key as it was made before, with the lines ended as on Windows
    (`crlf`) or as in the repository."""
    names = sorted([n for n in files if (n.startswith("tools/gamebuilder/") or n.startswith("tools/translator/"))
                    and not re.search(r"(/__pycache__/|\.pyc$)", n)] + [n for n in RUNTIME if n in files])
    listing = ""
    for n in names:
        data = files[n]
        if crlf:
            data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        listing += f"{n} {hashlib.sha256(data).hexdigest()}\n"
    return hashlib.sha256(listing.encode()).hexdigest()[:16]


def files_at(ref: str, repo: str = ROOT) -> dict:
    """The files the key is made from, as the commit `ref` has them."""
    listed = subprocess.run(["git", "-C", repo, "ls-tree", "-r", "--name-only", ref, "tools/gamebuilder",
                             "tools/translator"] + RUNTIME, capture_output=True, text=True, check=True).stdout.split()
    return {n: subprocess.run(["git", "-C", repo, "show", f"{ref}:{n}"], capture_output=True, check=True).stdout
            for n in listed}


def files_in(root: str = ROOT) -> dict:
    """The files the key is made from, in a source tree."""
    files = {}
    for top in ("tools/gamebuilder", "tools/translator"):
        for folder, _, names in os.walk(os.path.join(root, top)):
            for name in names:
                path = os.path.join(folder, name)
                files[os.path.relpath(path, root).replace(os.sep, "/")] = open(path, "rb").read()
    for n in RUNTIME:
        if os.path.isfile(os.path.join(root, n)):
            files[n] = open(os.path.join(root, n), "rb").read()
    return files


def main(argv: list) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--ref", help="a commit or tag instead of the source tree")
    parser.add_argument("--earlier", action="store_true", help="the key as it was made before")
    parser.add_argument("--crlf", action="store_true", help="with --earlier: as a Windows checkout made it")
    args = parser.parse_args(argv)
    files = files_at(args.ref) if args.ref else files_in()
    print(earlier_key_of(files, args.crlf) if args.earlier else key_of(files, 1 if args.ref else None))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
