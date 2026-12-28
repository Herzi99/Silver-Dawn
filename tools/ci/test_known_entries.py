"""Tests of the translator's known entries (tools/translator/known_entries.txt):
both releases get each of them, and the translator takes the release's own.

The places themselves are checked against both releases' code before a
release (tools/gamebuilder/compare_releases.py), which needs the ROMs; these
tests need none.
"""

from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "translator"))
sys.path.insert(0, str(ROOT / "gamebuilder"))
import translate_game  # noqa: E402
import release_match  # noqa: E402

# The farthest the same code lies from the European place in the American
# release (release_match.FARTHEST), and the memory code runs in: the
# game's (its fast memory and main memory) and Silver Dawn's BIOS code.
FARTHEST = release_match.FARTHEST
MEMORY = [(0x01FF8000, 0x02400000), (0xFFFF0000, 0xFFFF8000)]


def lines() -> list:
    out = []
    for number, line in enumerate(translate_game.KNOWN_ENTRIES.read_text(encoding="utf-8").splitlines(), 1):
        words = line.split("#", 1)[0].split()
        if words:
            out.append((number, words))
    return out


class KnownEntriesTest(unittest.TestCase):
    def test_every_entry_has_a_place_in_both_releases(self):
        self.assertTrue(lines())
        for number, words in lines():
            where = f"known_entries.txt:{number}"
            self.assertIn(len(words), (3, 4), where)
            self.assertIn(words[2], ("arm", "thumb"), where)
            europe, usa = int(words[0], 16), int(words[1], 16)
            for address in (europe, usa):
                self.assertTrue(any(low <= address < high for low, high in MEMORY), f"{where}: {address:#x}")
                self.assertEqual(address % (2 if words[2] == "thumb" else 4), 0, f"{where}: {address:#x}")
            self.assertLessEqual(abs(europe - usa), FARTHEST, f"{where}: the places are too far apart")
            if len(words) == 4:
                self.assertTrue(words[3].startswith("in="), where)
                for word in words[3][3:].split(","):
                    self.assertTrue(translate_game.module_names(word), where)

    def test_each_release_gets_every_line(self):
        europe = translate_game.read_known_entries(release="BO5P")
        usa = translate_game.read_known_entries(release="BO5E")
        self.assertEqual(len(europe), len(lines()))
        self.assertEqual(len(usa), len(lines()))
        self.assertEqual([(t, m) for _, t, m in europe], [(t, m) for _, t, m in usa])
        self.assertEqual(translate_game.read_known_entries(release="BO5J"), [])
        self.assertEqual(translate_game.read_known_entries(release=None), [])


def write(folder: Path, game: str | None, entries: str) -> Path:
    """A code folder of two overlays sharing memory, and a known entries file."""
    (folder / "arm9.bin").write_bytes(b"\x1e\xff\x2f\xe1" * 64)                # bx lr
    for number in (0, 1):
        (folder / f"overlay9_{number:04d}.bin").write_bytes(b"\x1e\xff\x2f\xe1" * 64)
    lines = ["# Silver Dawn code manifest, version 1"]
    if game:
        lines.append(f"game code={game} version=0")
    lines.append("arm9 load=0x02000000 entry=0x02000000 file=arm9.bin")
    for number in (0, 1):
        lines.append(f"overlay9 id={number} load=0x02100000 size=256 bss=0 init_start=0x02100000 "
                     f"init_end=0x02100000 file=overlay9_{number:04d}.bin")
    (folder / "manifest.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    known = folder / "known.txt"
    known.write_text(entries, encoding="utf-8")
    return known


ENTRIES = ("# test\n"
           "0x02000010 0x02000008 arm\n"
           "0x02100020 0x02100018 arm in=1\n"
           "0x02100030 0x02100028 arm in=arm9,0-1\n")


class ReleaseTest(unittest.TestCase):
    def entries(self, game: str | None) -> dict:
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            known = write(folder, game, ENTRIES)
            return {m["name"]: m["entries"] for m in translate_game.plan_modules(folder, known)}

    def test_the_manifest_names_the_release(self):
        with tempfile.TemporaryDirectory() as temp:
            write(Path(temp), "BO5E", "")
            self.assertEqual(translate_game.read_manifest(Path(temp) / "manifest.txt")["game"], "BO5E")
            write(Path(temp), None, "")
            self.assertIsNone(translate_game.read_manifest(Path(temp) / "manifest.txt")["game"])

    def test_the_translator_takes_the_releases_own_places(self):
        europe = self.entries("BO5P")
        self.assertIn((0x02000010, False), europe["arm9"])
        self.assertNotIn((0x02100020, False), europe["overlay9_0000"])
        self.assertIn((0x02100020, False), europe["overlay9_0001"])
        self.assertIn((0x02100030, False), europe["overlay9_0000"])
        self.assertIn((0x02100030, False), europe["overlay9_0001"])
        usa = self.entries("BO5E")
        self.assertIn((0x02000008, False), usa["arm9"])
        self.assertNotIn((0x02000010, False), usa["arm9"])
        self.assertIn((0x02100018, False), usa["overlay9_0001"])
        self.assertNotIn((0x02100018, False), usa["overlay9_0000"])
        self.assertIn((0x02100028, False), usa["overlay9_0000"])

    def test_another_release_gets_no_known_entries(self):
        for game in ("BO5J", None):
            found = self.entries(game)
            self.assertEqual(found["arm9"], [(0x02000000, False)], game)
            self.assertEqual(found["overlay9_0001"], [], game)


class MatchTest(unittest.TestCase):
    def test_code_is_found_where_it_moved(self):
        code = bytes(range(256)) * 4
        moved = b"\x00" * 0xC0 + code
        self.assertEqual(release_match.match_offset(moved, 0xC0 + 0x100, code), 0x100)
        self.assertEqual(release_match.match_offset(code, 0x100, moved), 0x1C0)
        # A call elsewhere (other bytes) inside the compared code still matches.
        changed = bytearray(moved)
        changed[0xC0 + 0x108:0xC0 + 0x10C] = b"\xaa\xbb\xcc\xeb"
        self.assertEqual(release_match.match_offset(code, 0x100, bytes(changed)), 0x1C0)
        self.assertIsNone(release_match.match_offset(code, 0x100, b"\x55" * 2048))

    def test_module_lists(self):
        names = [f"overlay9_{n:04d}" for n in (1, 2, 3, 7, 9, 10)] + ["arm9"]
        text = release_match.module_list(names)
        self.assertEqual(text, "arm9,1-3,7,9-10")
        back = [n for w in text.split(",") for n in translate_game.module_names(w)]
        self.assertEqual(sorted(back), sorted(names))


if __name__ == "__main__":
    unittest.main()
