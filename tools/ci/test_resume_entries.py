"""Tests of the places where translated code can also be entered: where a
thread can be resumed inside a function (arm_analysis.resume_places), each
of them an entry of the function's own translation (translate_game.py)."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "translator"))
import translate_game  # noqa: E402
from dslab import arm_analysis  # noqa: E402

BASE = 0x02000000

# A loop with a BIOS call after it, in ARM code:
#   0x02000000  mov r0, #3
#   0x02000004  subs r0, r0, #1     the loop's head: polled before the branch back
#   0x02000008  bne 0x02000004
#   0x0200000C  swi 0x10000         a BIOS call, which can switch threads
#   0x02000010  bx lr               where the BIOS call returns to
LOOP = [0xE3A00003, 0xE2500001, 0x1AFFFFFD, 0xEF010000, 0xE12FFF1E]

# The same, with a call to the loop's head as a function of its own:
#   0x02000014  bl 0x02000004
#   0x02000018  bx lr
CALLER = [0xEBFFFFFA, 0xE12FFF1E]


# Calls whose callee can save the thread's context to be resumed later:
#   0x02000000  push {r4, lr}
#   0x02000004  blx r1              through a register: the callee is not known
#   0x02000008  bl 0x02100000       a function of another module
#   0x0200000C  pop {r4, pc}
CALLS = [0xE92D4010, 0xE12FFF31, 0xEB03FFFC, 0xE8BD8010]
ELSEWHERE = (0x02100000, False)


def module(words: list, entries: list) -> dict:
    data = struct.pack(f"<{len(words)}I", *words)
    return {"name": "arm9", "prefix": "f", "overlay": -1, "regions": [("main", BASE, data)],
            "entries": entries, "ranges": [(BASE, BASE + len(data))]}


def functions(m: dict) -> dict:
    return arm_analysis.find_functions(translate_game.image_of(m), m["entries"], scan_pointers=False)


class ResumePlacesTest(unittest.TestCase):
    def test_a_loops_head_and_the_place_after_a_bios_call(self):
        fn = functions(module(LOOP, [(BASE, False)]))[(BASE, False)]
        self.assertEqual(arm_analysis.resume_places(fn), {(BASE + 4, False), (BASE + 0x10, False)})

    def test_where_a_call_through_a_register_returns(self):
        fn = functions(module(CALLS, [(BASE, False)]))[(BASE, False)]
        self.assertEqual(fn.calls, {ELSEWHERE})
        self.assertEqual(arm_analysis.resume_places(fn), {(BASE + 8, False)})

    def test_where_a_call_to_a_function_that_returns_twice_returns(self):
        fn = functions(module(CALLS, [(BASE, False)]))[(BASE, False)]
        self.assertEqual(arm_analysis.resume_places(fn, frozenset({ELSEWHERE})), {(BASE + 8, False), (BASE + 0xC, False)})

    def test_each_place_is_an_entry_of_the_functions_own_translation(self):
        m = module(LOOP, [(BASE, False)])
        with tempfile.TemporaryDirectory() as out:
            result = translate_game.lift({"module": m, "out": out, "direct": []})
            code = (Path(out) / "arm9" / "code_000.cpp").read_text(encoding="utf-8")
        self.assertEqual([(a, name) for a, name, _, _ in result["table"]],
                         [(BASE, "f_02000000"), (BASE + 4, "f_02000004r"), (BASE + 0x10, "f_02000010r")])
        self.assertEqual(result["functions"], 1)
        self.assertEqual(result["resume_entries"], 2)
        # One translation, entered at either place; each entry with the
        # function's code bytes, so that each is checked against memory.
        self.assertEqual(code.count("++c.executed;"), len(LOOP))
        self.assertIn("case 0x02000004u: goto L_02000004;", code)
        self.assertIn("case 0x02000010u: goto L_02000010;", code)
        self.assertIn("void f_02000004r(Cpu& c) {", code)
        runs = {a: r for a, _, r, _ in result["table"]}
        self.assertEqual(runs[BASE + 4], runs[BASE])
        # Only the function has a flag "changed": the run-time enters at
        # the places, after comparing the code.
        self.assertEqual([changed for _, _, _, changed in result["table"]], [True, False, False])
        self.assertNotIn("f_02000004r_changed", code)

    def test_no_entry_where_a_function_starts(self):
        m = module(LOOP + CALLER, [(BASE, False), (BASE + 0x14, False)])
        with tempfile.TemporaryDirectory() as out:
            result = translate_game.lift({"module": m, "out": out, "direct": []})
        names = {a: name for a, name, _, _ in result["table"]}
        # The loop's head is a function of its own (it is called): entered
        # there, not as a place inside the function at 0x02000000.
        self.assertEqual(names[BASE + 4], "f_02000004")
        self.assertEqual(sorted(names), [BASE, BASE + 4, BASE + 0x10, BASE + 0x14])
        self.assertEqual(len(names), len(result["table"]))


if __name__ == "__main__":
    unittest.main()
