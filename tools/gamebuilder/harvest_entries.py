#!/usr/bin/env python3
"""Collect known entries for the translator from Silver Dawn's not-native logs.

Usage: harvest_entries.py --eu-code DIR --us-code DIR [--release BO5P|BO5E]
                          [--least N] [--write] [--jobs N] [BO5P:|BO5E:]LOG...

Each log (not-native-*.log, next to Silver Dawn's other logs) lists the places
a run entered the interpreter. A place where "no translated code starts here"
is an entry the translator could not find by itself: the game was seen to jump
there. Which release ran is given before the log's name (BO5E:LOG), with
--release, or by the log itself if it names the game code; the same code is
looked for in the other release (release_match.py), so that each entry goes
into tools/translator/known_entries.txt for both. --eu-code and --us-code are
the program code of both ROMs, as `silver-dawn --extract-code ROM DIR` writes
it (keep it out of the repository).

Places already known for that release are left out, and so are places the
translator starts translated code at by itself (a function, or a place
inside one where a thread can be resumed: a log of an earlier library can
name them), and the copy protection's memory, whose code is decrypted while
it runs. A place whose
code is not found in the other release is listed but not written. Without
--write the new entries are only listed; with it they are appended, under
one comment line naming the logs.
"""
import argparse
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_match  # noqa: E402
from release_match import translate_game  # noqa: E402

SEEDS = translate_game.KNOWN_ENTRIES
# The copy protection decrypts its code here while it runs: nothing to
# translate. In both releases (0x1A0 lower in the American one).
PROTECTED = {"BO5P": (0x021F78C0, 0x021FA000), "BO5E": (0x021F7720, 0x021F9E60)}
LINE = re.compile(r'^0x([0-9A-Fa-f]{8})\t(ARM|Thumb)\t(\d+)\t(\d+)\t\S+\t([^\t]+)\t(.+)$')
# The release a log is of, from its first lines (the game code is named).
RELEASE = re.compile(r'\b(BO5P|BO5E)\b')


def known(release: str) -> set:
    return {(a, t) for a, t, _ in translate_game.read_known_entries(SEEDS, release)}


def release_of(path: str) -> str | None:
    with open(path, encoding='utf-8', errors='replace') as fp:
        for _, line in zip(range(20), fp):
            m = RELEASE.search(line)
            if m:
                return m.group(1)
    return None


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--eu-code", type=Path, required=True)
    parser.add_argument("--us-code", type=Path, required=True)
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--release", choices=("BO5P", "BO5E"),
                        help="the release of the logs, when they do not name it")
    parser.add_argument("--least", type=int, default=0,
                        help="leave out places where fewer instructions were interpreted")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("logs", nargs="+")
    args = parser.parse_args(argv)
    code = {"BO5P": release_match.Code(args.eu_code), "BO5E": release_match.Code(args.us_code)}
    for release, folder in (("BO5P", args.eu_code), ("BO5E", args.us_code)):
        if code[release].release != release:
            print(f"error: {folder} is not the code of {release}", file=sys.stderr)
            return 1
    starts = {"BO5P": translate_game.translated_starts(args.eu_code, args.jobs),
              "BO5E": translate_game.translated_starts(args.us_code, args.jobs)}
    found, names = {}, []
    for path in args.logs:
        given, sep, rest = path.partition(":")
        if sep and given in PROTECTED:
            release, path = given, rest
        else:
            release = release_of(path) or args.release
        if release is None:
            print(f"error: {path} does not say which release ran; give --release", file=sys.stderr)
            return 1
        names.append(f"{release} {os.path.basename(path)}")
        have = known(release)
        low, high = PROTECTED[release]
        for line in open(path, encoding='utf-8', errors='replace'):
            m = LINE.match(line.rstrip('\n'))
            if not m or m.group(6) != 'no translated code starts here':
                continue
            addr = int(m.group(1), 16) & ~1
            thumb = m.group(2) == 'Thumb'
            if (addr, thumb) in have or (addr, thumb) in starts[release] or low <= addr < high:
                continue
            key = (release, addr, thumb)
            n = int(m.group(4)) + found.get(key, (0, ''))[0]
            found[key] = (n, m.group(5))
    rows = sorted(found.items(), key=lambda kv: -kv[1][0])
    lines, added = [], set()
    for (release, addr, thumb), (n, mem) in rows:
        if n < args.least or (release, addr, thumb) in added:
            continue
        european = release == "BO5P"
        other = "BO5E" if european else "BO5P"
        made = release_match.entry_lines(addr, thumb, release_match.Matcher(code[release], code[other]),
                                         release_match.Matcher(code[other], code[release]), european)
        where = f'{release} {addr:#010x} {"thumb" if thumb else "arm"}  # {n} instructions interpreted ({mem})'
        if not made:
            print(f'{where}: not found in the {other} release, left out')
            continue
        # The other release's logs name the same places: each is written once.
        new = []
        for line in made:
            words = line.split()
            pair = (("BO5P", int(words[0], 16), thumb), ("BO5E", int(words[1], 16), thumb))
            if pair[0] in added and pair[1] in added:
                continue
            added.update(pair)
            new.append(line)
        if not new:
            continue
        print(where)
        for line in new:
            print(f'  {line}')
        lines += [f'{line}  # {n} instructions interpreted' for line in new]
    if args.write and lines:
        with open(SEEDS, 'a', encoding='utf-8', newline='\n') as fp:
            fp.write(f'# from {", ".join(names)}\n')
            fp.write("".join(line + "\n" for line in lines))
    sys.stdout.flush()
    print(f'{len(lines)} new lines' + (' written' if args.write and lines else ''), file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
