#!/usr/bin/env python3
"""Collect known entries for the translator from Bright Dawn's not-native logs.

Usage: harvest_entries.py [--write] LOG...

Each log (not-native-*.log, next to Bright Dawn's other logs) lists the places
a run entered the interpreter. A place where "no translated code starts here"
is an entry the translator could not find by itself: the game was seen to jump
there. Places already in tools/translator/known_entries.txt are left out, and
so is the copy protection's memory, whose code is decrypted while it runs.
Without --write the new entries are only listed; with it they are appended,
under one comment line naming the logs.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SEEDS = os.path.join(ROOT, 'translator', 'known_entries.txt')
# The copy protection decrypts its code here while it runs: nothing to translate.
PROTECTED = (0x021F78C0, 0x021FA000)
LINE = re.compile(r'^0x([0-9A-Fa-f]{8})\t(ARM|Thumb)\t(\d+)\t(\d+)\t\S+\t([^\t]+)\t(.+)$')


def known():
    out = set()
    if os.path.exists(SEEDS):
        for line in open(SEEDS):
            m = re.match(r'\s*0x([0-9A-Fa-f]+)', line)
            if m:
                out.add(int(m.group(1), 16) & ~1)
    return out


def main(argv):
    write = '--write' in argv
    logs = [a for a in argv if a != '--write']
    have = known()
    found = {}
    for path in logs:
        for line in open(path, encoding='utf-8', errors='replace'):
            m = LINE.match(line.rstrip('\n'))
            if not m or m.group(6) != 'no translated code starts here':
                continue
            addr = int(m.group(1), 16) & ~1
            if addr in have or PROTECTED[0] <= addr < PROTECTED[1]:
                continue
            thumb = m.group(2) == 'Thumb'
            n = int(m.group(4))
            old = found.get(addr)
            found[addr] = (thumb, n + (old[1] if old else 0), m.group(5))
    rows = sorted(found.items(), key=lambda kv: -kv[1][1])
    for addr, (thumb, n, mem) in rows:
        print(f'{addr:#010x} {"thumb" if thumb else "arm"}  # {n} instructions interpreted ({mem})')
    if write and rows:
        with open(SEEDS, 'a') as fp:
            fp.write(f'# from {", ".join(os.path.basename(p) for p in logs)}\n')
            for addr, (thumb, n, mem) in rows:
                fp.write(f'{addr:#010x} {"thumb" if thumb else "arm"}  # {n} instructions interpreted\n')
    print(f'{len(rows)} new entries' + (' written' if write and rows else ''), file=sys.stderr)


if __name__ == '__main__':
    main(sys.argv[1:])
