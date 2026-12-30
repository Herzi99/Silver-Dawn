"""Tests of the stations of the test run through the game (no ROM needed)."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import playthrough  # noqa: E402
import stations  # noqa: E402


class StationsTest(unittest.TestCase):
    def test_every_station_plans_and_presses(self):
        for name, spec in stations.STATIONS.items():
            with self.subTest(name):
                steps = playthrough.plan(spec["steps"])
                self.assertTrue(playthrough.holds(steps))
                self.assertEqual(steps[0]["name"], "load")
                self.assertEqual(steps[-1]["name"], "save")
                self.assertIn("reload", spec)

    def test_a_battle_begins_at_its_log_line(self):
        battles = [s for spec in stations.STATIONS.values() for s in spec["steps"] if s["name"] == "battle"]
        self.assertTrue(battles)
        for s in battles:
            self.assertEqual(s["anchor"], "a battle began")

    def test_a_battle_lasts_until_the_field_is_back(self):
        battles = [s for spec in stations.STATIONS.values() for s in spec["steps"] if s["name"] == "battle"]
        for s in battles:
            self.assertEqual(s["until"], "back on the field after the battle")
            # A pressed on to the step's latest end.
            last = max(int(h.split("@")[1].split("-")[0]) for h in s["hold"])
            self.assertGreater(last, s["frames"] - 100)

    def test_a_walk_to_a_battle_dismisses_messages(self):
        walk = stations.dismissing(["left@0-90"], 600, every=250)
        self.assertEqual(walk, ["left@0-90", "b@250-254", "b@500-504"])

    def test_the_list_names_a_station_and_a_save(self):
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
            f.write("# station save label\ntueftler /a/b.sav first\n\nouroboros /c.sav\n")
        try:
            self.assertEqual(stations.read_list(f.name),
                             [("tueftler", "/a/b.sav", "first"), ("ouroboros", "/c.sav", "ouroboros")])
        finally:
            os.remove(f.name)
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
            f.write("nowhere /a.sav\n")
        try:
            with self.assertRaises(ValueError):
                stations.read_list(f.name)
        finally:
            os.remove(f.name)

    def test_the_table_has_a_column_a_step(self):
        report = {"run": [{"pass": True}], "steps": [{"name": "load", "pass": True}, {"name": "save", "pass": False}]}
        text = stations.table([("tueftler", "EU", report), ("tueftler", "US", None)])
        lines = text.splitlines()
        self.assertIn("| tueftler | EU | PASS | PASS | n/a", lines[2])
        self.assertIn("FAIL (no report)", lines[3])

    def test_a_station_that_differs_between_the_releases_is_named(self):
        def report(save_passes):
            return {"run": [{"pass": True}],
                    "steps": [{"name": "load", "pass": True}, {"name": "save", "pass": save_passes}]}
        same = [("a", "EU", report(False)), ("a", "US", report(False))]
        self.assertEqual(stations.differences(same), [])
        odd = [("a", "EU", report(True)), ("a", "US", report(False)), ("b", "EU", report(True)), ("b", "US", None)]
        self.assertEqual(stations.differences(odd), ["EU != US at a: save PASS / FAIL",
                                                     "EU != US at b: a run without a report"])


if __name__ == "__main__":
    unittest.main()
