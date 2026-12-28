"""Tests of the playthrough check's parts that need no ROM (run by CI)."""

import json
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import playthrough  # noqa: E402


class PlanTest(unittest.TestCase):
    def test_steps_follow_each_other(self):
        steps = playthrough.plan([{"name": "a", "frames": 100}, {"name": "b", "frames": 50}], 1300)
        self.assertEqual([(s["first"], s["last"]) for s in steps], [(1300, 1399), (1400, 1449)])

    def test_an_anchor_ends_the_step_before(self):
        steps = playthrough.plan([{"name": "walk", "frames": 1000}, {"name": "battle", "frames": 200}], 1300,
                                 {1: 1500})
        self.assertEqual([(s["first"], s["last"]) for s in steps], [(1300, 1499), (1500, 1699)])

    def test_a_step_ends_at_its_log_line(self):
        steps = playthrough.plan([{"name": "battle", "frames": 9000}, {"name": "save", "frames": 700}], 1300,
                                 ends={0: 2499})
        self.assertEqual([(s["first"], s["last"]) for s in steps], [(1300, 2499), (2500, 3199)])
        # Presses of the battle past its end are left out.
        self.assertEqual(playthrough.holds([dict(steps[0], hold=["a@1100-1104", "a@1300-1304"])]),
                         ["--hold", "a@2400-2404"])

    def test_presses_count_from_the_step(self):
        self.assertEqual(playthrough.parse_hold("a@10-14", 1300), ["--hold", "a@1310-1314"])
        self.assertEqual(playthrough.parse_hold("touch:10,180@5", 100), ["--touch", "10,180@105-109"])
        self.assertEqual(playthrough.parse_hold("wheel:128,100@0-80", 0), ["--psynergy-wheel", "128,100@0-80"])
        with self.assertRaises(ValueError):
            playthrough.parse_hold("jump:1,2@0", 0)

    def test_presses_past_the_step_are_cut(self):
        self.assertEqual(playthrough.parse_hold("left@50-150", 1000, 1100), ["--hold", "left@1050-1100"])
        self.assertEqual(playthrough.parse_hold("left@200-250", 1000, 1100), [])

    def test_the_example_is_valid(self):
        here = os.path.dirname(os.path.abspath(__file__))
        with open(os.path.join(here, "example_steps.json"), encoding="utf-8") as f:
            spec = json.load(f)
        steps = playthrough.plan(spec["steps"])
        self.assertTrue(playthrough.holds(steps))


class LogTest(unittest.TestCase):
    TEXT = "\n".join([
        "2026-12-28 00:00:01.000    1.000 INFO  game     started",
        "2026-12-28 00:00:02.000    2.000 DEBUG game     frame 60: 60.0 frames/s, 60.0 pictures/s",
        "2026-12-28 00:00:02.500    2.500 INFO  game     a battle began",
        "2026-12-28 00:00:03.000    3.000 DEBUG game     frame 120: 60.0 frames/s, 60.0 pictures/s",
        "2026-12-28 00:00:04.000    4.000 WARN  game     the game has not finished a frame for 10 s: it may be stuck",
    ])

    def test_lines_get_their_frame(self):
        log = playthrough.Log(self.TEXT)
        self.assertEqual([s for _, s in log.between(80, 100)], ["INFO game a battle began"])
        self.assertEqual(log.frame_at(2.5), 90)

    def test_faults_are_found(self):
        log = playthrough.Log(self.TEXT)
        self.assertEqual(len(playthrough.faults(log, 0, 1000)), 1)
        self.assertEqual(len(playthrough.warnings(log)), 1)


class SaveTest(unittest.TestCase):
    def block(self, count, frames, level):
        b = bytearray(0x4000)
        b[0:8] = b"TLMCDDSG"
        struct.pack_into("<I", b, 0x14, count)
        struct.pack_into("<I", b, 0x38, frames)
        struct.pack_into("<H", b, 0x70, level)
        return bytes(b)

    def test_the_newest_block_counts(self):
        data = self.block(3, 600, 4) + self.block(5, 1200, 6) + bytes(0x4000)
        self.assertEqual(playthrough.save_summary(data), {"count": 5, "frames": 1200, "level": 6})
        self.assertIsNone(playthrough.save_summary(bytes(0x8000)))
        self.assertEqual(playthrough.play_time(60 * 60 * 61), "1:01")


if __name__ == "__main__":
    unittest.main()
