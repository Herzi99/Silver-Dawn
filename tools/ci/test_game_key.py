"""Tests of tools/ci/game_key.py and of the earlier releases' keys
(src/runtime/earlier_game_keys.h)."""

from __future__ import annotations

import os
import re
import subprocess
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_key  # noqa: E402

BUILDER = b'"""The builder."""\nLIBRARY_REVISION = 1\nprint("Step 1 of 5")\n'
FILES = {
    "tools/gamebuilder/build_game.py": BUILDER,
    "tools/gamebuilder/harvest_entries.py": b"print('entries')\n",
    "tools/translator/translate_game.py": b"def lift(): pass\n",
    "tools/translator/dslab/arm_lift.py": b"HEADER = 1\n",
    "tools/translator/known_entries.txt": b"0x02000000 0\n",
    "tools/translator/README.md": b"# The translator\n",
    "tools/translator/check_runtime_header.py": b"print('check')\n",
    "src/runtime/ds_cpu.h": b"struct Cpu {};\n",
    "src/runtime/translated_table.h": b"struct TranslatedEntry {};\n",
    "src/runtime/game_library.h": b"struct BdGameLibrary {};\n",
    "src/runtime/game_library_glue.cpp": b"// glue\n",
}


def changed(name: str, data: bytes) -> dict:
    files = dict(FILES)
    files[name] = data
    return files


def has_ref(ref: str) -> bool:
    return subprocess.run(["git", "-C", game_key.ROOT, "rev-parse", "-q", "--verify", ref + "^{commit}"],
                          capture_output=True).returncode == 0


class KeyTest(unittest.TestCase):
    def test_changes_that_make_no_other_library_keep_the_key(self):
        key = game_key.key_of(FILES)
        self.assertEqual(len(key), 16)
        for name, data in [("tools/gamebuilder/build_game.py", BUILDER + b'print("Jobs: 32")\n'),
                           ("tools/gamebuilder/harvest_entries.py", b"print('more entries')\n"),
                           ("tools/translator/README.md", b"# The translator, explained\n"),
                           ("tools/translator/check_runtime_header.py", b"print('checked')\n")]:
            self.assertEqual(game_key.key_of(changed(name, data)), key, name)
        # A Windows checkout, its lines ended in CR LF.
        crlf = {n: d.replace(b"\n", b"\r\n") for n, d in FILES.items()}
        self.assertEqual(game_key.key_of(crlf), key)

    def test_changes_to_what_the_library_is_made_of_make_a_new_key(self):
        key = game_key.key_of(FILES)
        for name, data in [("tools/translator/translate_game.py", b"def lift(): return 1\n"),
                           ("tools/translator/dslab/arm_lift.py", b"HEADER = 2\n"),
                           ("tools/translator/known_entries.txt", b"0x02000000 0\n0x02000100 1\n"),
                           ("tools/translator/dslab/new_module.py", b"x = 1\n"),
                           ("src/runtime/ds_cpu.h", b"struct Cpu { int depth; };\n"),
                           ("src/runtime/game_library_glue.cpp", b"// glue, changed\n"),
                           ("tools/gamebuilder/build_game.py", BUILDER.replace(b"REVISION = 1", b"REVISION = 2"))]:
            self.assertNotEqual(game_key.key_of(changed(name, data)), key, name)

    def test_a_builder_without_its_revision_is_refused(self):
        with self.assertRaises(ValueError):
            game_key.key_of(changed("tools/gamebuilder/build_game.py", b"print(1)\n"))

    def test_the_earlier_key_counted_every_file_byte_for_byte(self):
        key = game_key.earlier_key_of(FILES)
        self.assertNotEqual(game_key.earlier_key_of(changed("tools/translator/README.md", b"#\n")), key)
        self.assertNotEqual(game_key.earlier_key_of(FILES, crlf=True), key)

    def test_this_source_tree_has_a_key(self):
        self.assertRegex(game_key.key_of(game_key.files_in()), r"^[0-9a-f]{16}$")


# The table of earlier keys: each line, with the releases its comment names,
# made again from git (skipped where the checkout has not got the tags).
EARLIER = [
    # (releases, earlier key Linux, Windows, files of the key of now taken from)
    (["v0.1.0-pre.432", "v0.1.0-pre.436", "v0.1.0-pre.469"], "ac931b6412eecc5e", "ebe15eed27a9b101", None),
    # Up to pre.428 the translator ran any number of processes at once; with
    # pre.432's translate_game.py (MOST_JOBS) their files are pre.432's.
    (["v0.1.0-pre.228", "v0.1.0-pre.389", "v0.1.0-pre.428"], "55879afb1ad31aa2", "64c47aa60fce9fe4",
     ("v0.1.0-pre.432", ["tools/translator/translate_game.py"])),
]


def table() -> list:
    path = os.path.join(game_key.ROOT, "src", "runtime", "earlier_game_keys.h")
    text = open(path, encoding="utf-8").read()
    return re.findall(r'\{"([0-9a-f]{16})", "([0-9a-f]{16})"\}', text)


class EarlierKeysTest(unittest.TestCase):
    def test_the_table_has_every_release_line_and_nothing_else(self):
        rows = table()
        listed = {k for k, _ in rows}
        wanted = {k for _, linux, windows, _ in EARLIER for k in (linux, windows)}
        self.assertEqual(listed, wanted)
        self.assertEqual(len(rows), len(wanted))

    def test_each_earlier_key_is_the_releases_and_maps_to_its_files_key(self):
        same_as = dict(table())
        for releases, linux, windows, through in EARLIER:
            for ref in releases:
                if not has_ref(ref):
                    self.skipTest(f"{ref} is not in this checkout")
                files = game_key.files_at(ref)
                self.assertEqual(game_key.earlier_key_of(files), linux, ref)
                self.assertEqual(game_key.earlier_key_of(files, crlf=True), windows, ref)
                if through:
                    later, names = through
                    later_files = game_key.files_at(later)
                    for name in names:
                        files[name] = later_files[name]
                self.assertEqual(game_key.key_of(files, 1), same_as[linux], ref)
                self.assertEqual(same_as[linux], same_as[windows])

    def test_the_reviewed_translator_difference_is_the_number_of_processes_only(self):
        if not has_ref("v0.1.0-pre.428") or not has_ref("v0.1.0-pre.432"):
            self.skipTest("the releases are not in this checkout")
        diff = subprocess.run(["git", "-C", game_key.ROOT, "diff", "-U0", "v0.1.0-pre.428", "v0.1.0-pre.432", "--",
                               "tools/translator", *game_key.RUNTIME], capture_output=True, text=True, check=True).stdout
        changed_lines = [line[1:].strip() for line in diff.splitlines()
                         if line[:1] in "+-" and not line.startswith(("+++", "---"))]
        for line in changed_lines:
            self.assertTrue(line == "" or line.startswith("#") or "MOST_JOBS" in line, line)


if __name__ == "__main__":
    unittest.main()
