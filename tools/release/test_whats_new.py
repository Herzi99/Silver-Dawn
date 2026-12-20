"""Tests of whats_new.py, on a git repository made up here.

Run with: python3 -m unittest discover -s tools/release
"""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

import release_notes as rn
import whats_new as wn
from test_release_notes import MadeUpRepository


class KindTest(unittest.TestCase):
    def test_an_entry_may_name_its_kind(self) -> None:
        self.assertEqual(wn.classify("Fixed: the title screen"), ("fixed", "the title screen"))
        self.assertEqual(wn.classify("better:  menus open faster"), ("better", "menus open faster"))
        self.assertEqual(wn.classify("New: Djinn tracker"), ("new", "Djinn tracker"))
        # A topic before a colon is no kind.
        self.assertEqual(rn.split_kind("Djinn tracker: pictures"), (None, "Djinn tracker: pictures"))

    def test_otherwise_it_is_guessed(self) -> None:
        self.assertEqual(wn.classify("No longer a crash on the title")[0], "fixed")
        self.assertEqual(wn.classify("Outlines off by default")[0], "better")
        self.assertEqual(wn.classify("Practice battles at the training ground")[0], "new")

    def test_entries_for_developers_are_left_out(self) -> None:
        kept = wn.for_players(["Tests: a test", "Project map: the launcher", 'Revert "Something"',
                               "Party follow: trace the leader (temporary)", "Program language: Italian"])
        self.assertEqual(kept, [("new", "Program language: Italian")])

    def test_the_release_description_leaves_the_kind_out(self) -> None:
        text = rn.compose("S", "B", "v0.1.0-pre.2", rn.Previous("v0.1.0-pre.1", "abc"), ["Fixed: the title"], None)
        self.assertIn("- the title", text)
        self.assertNotIn("Fixed:", text)


class SectionsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.repo = MadeUpRepository(Path(self.temp.name))

    def tearDown(self) -> None:
        self.temp.cleanup()

    def history(self) -> None:
        self.repo.commit("Start")
        self.repo.tag("v0.1.0-pre.1")
        self.repo.commit("Add sound\n\nRelease-Note: Sound plays.")
        self.repo.tag("v0.1.0-pre.2")
        self.repo.commit("Tidy\n\nRelease-Note: none")
        self.repo.commit("Fix the title\n\nRelease-Note: Fixed: the title screen no longer stutters")

    def test_a_test_build_has_its_own_section_first(self) -> None:
        self.history()
        found = wn.sections(self.repo.root, "HEAD", "0.1.0", "dev")
        self.assertEqual([(s.number, s.tag) for s in found], [(wn.THIS_BUILD, ""), (2, "v0.1.0-pre.2")])
        self.assertEqual(found[0].entries, [("fixed", "the title screen no longer stutters")])
        self.assertEqual(found[1].entries, [("new", "Sound plays.")])

    def test_a_release_build_is_named_by_its_tag_to_be(self) -> None:
        self.history()
        found = wn.sections(self.repo.root, "HEAD", "0.1.0", "pre.3")
        self.assertEqual(found[0].tag, "v0.1.0-pre.3")
        self.assertEqual(found[0].number, 3)

    def test_a_build_of_a_tagged_release_lists_it_once(self) -> None:
        self.history()
        self.repo.tag("v0.1.0-pre.3")
        found = wn.sections(self.repo.root, "HEAD", "0.1.0", "pre.3")
        self.assertEqual([s.number for s in found], [3, 2])

    def test_without_an_earlier_release_nothing(self) -> None:
        self.repo.commit("Start\n\nRelease-Note: Everything")
        self.assertEqual(wn.sections(self.repo.root, "HEAD", "0.1.0", "dev"), [])

    def test_without_git_nothing(self) -> None:
        self.assertEqual(wn.sections(Path(self.temp.name) / "nothing", "HEAD", "0.1.0", "dev"), [])

    def test_a_new_mod_kit_is_said(self) -> None:
        workflow = self.repo.root / ".github" / "workflows" / "ci.yml"
        workflow.parent.mkdir(parents=True)
        workflow.write_text("          sd_tag=0.2.7Beta\n")
        self.repo.run("add", ".github")
        self.repo.commit("Start")
        self.repo.tag("v0.1.0-pre.1")
        workflow.write_text("          sd_tag=0.2.8Beta\n")
        self.repo.run("add", ".github")
        self.repo.commit("Silver Dusk 0.2.8\n\nRelease-Note: none")
        found = wn.sections(self.repo.root, "HEAD", "0.1.0", "dev")
        self.assertEqual(found[0].entries, [("better", "Silver Dusk's mod kit: version 0.2.8Beta")])

    def test_the_file_is_cpp_and_written_only_when_changed(self) -> None:
        self.history()
        out = Path(self.temp.name) / "out" / "notes.cpp"
        wn.main(["--repo", str(self.repo.root), "--version", "0.1.0", "--out", str(out)])
        text = out.read_text(encoding="utf-8")
        self.assertIn("embedded_release_notes()", text)
        self.assertIn('{ChangeKind::Fixed, "the title screen no longer stutters"}', text)
        before = out.stat().st_mtime_ns
        wn.main(["--repo", str(self.repo.root), "--version", "0.1.0", "--out", str(out)])
        self.assertEqual(out.stat().st_mtime_ns, before)

    def test_quotes_are_escaped(self) -> None:
        self.assertEqual(wn.cpp_string('a "b" \\ c'), '"a \\"b\\" \\\\ c"')


if __name__ == "__main__":
    unittest.main()
