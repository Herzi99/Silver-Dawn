"""Tests of discord_note.py.

Run with: python3 -m pytest tools/test_discord_note.py
(or python3 -m unittest discover -s tools -p "test_discord_note.py")
"""

from __future__ import annotations

import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

import discord_note as dn

NOTES = """## What's new

- **New:** The **Psynergy wheel**: hold the right mouse button and a wheel opens. Point and let go.
- **Better:** The music keeps a steadier pace.
- **Fixed:** The game no longer stops in the pond of Barai (the [pond](https://example.org)).
- Clicks in menus work with `HD text` on.

Works the same with the European (BO5P) and the American (BO5E) ROM.

---

## Was ist neu

- **Neu:** Das Psynergy-Rad.
"""


class DiscordNoteTest(unittest.TestCase):
    def test_points_are_the_english_ones_made_plain(self) -> None:
        points = dn.points(NOTES)
        self.assertEqual(points, [
            "New: The Psynergy wheel: hold the right mouse button and a wheel opens.",
            "Better: The music keeps a steadier pace.",
            "Fixed: The game no longer stops in the pond of Barai (the pond).",
            "Clicks in menus work with HD text on.",
        ])
        self.assertFalse(any("Neu" in p for p in points))

    def test_at_most_six_points(self) -> None:
        notes = "## What's new\n\n" + "".join(f"- Point number {n}.\n" for n in range(10))
        self.assertEqual(len(dn.points(notes)), dn.MOST)

    def test_at_least_three_points(self) -> None:
        points = dn.points("## What's new\n\n- **Fixed:** One thing.\n\n---\n\n- Eins.\n")
        self.assertEqual(points[0], "Fixed: One thing.")
        self.assertEqual(len(points), dn.FEWEST)
        self.assertEqual(points[1:], dn.ALWAYS[:2])

    def test_a_long_point_is_shortened(self) -> None:
        long = "- " + "The party (in the German game, Wolkenpfad) " + "walks on and on " * 20 + "here."
        (point,) = [p for p in dn.points("## What's new\n\n" + long) if p.startswith("The party")]
        self.assertLessEqual(len(point), dn.LONGEST)
        self.assertTrue(point.endswith("..."))
        self.assertNotIn("Wolkenpfad", point)

    def test_announcement_has_version_link_and_points(self) -> None:
        text = dn.announcement(NOTES, "v0.1.0-pre.500")
        lines = text.splitlines()
        self.assertEqual(lines[0], "**Silver Dawn v0.1.0-pre.500 is out!**")
        self.assertIn("Download: <https://github.com/Herzi99/Silver-Dawn/releases/tag/v0.1.0-pre.500>", lines)
        bullets = [line for line in lines if line.startswith("- ")]
        self.assertTrue(dn.FEWEST <= len(bullets) <= dn.MOST)

    def test_without_a_version_the_latest_release_is_linked(self) -> None:
        text = dn.announcement(NOTES, None)
        self.assertIn("releases/latest", text)

    def test_notes_without_the_heading_are_read_whole(self) -> None:
        self.assertEqual(dn.points("- One.\n- Two.\n- Three.\n")[:3], ["One.", "Two.", "Three."])

    def test_main_reads_a_notes_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "notes.md"
            path.write_text(NOTES, encoding="utf-8")
            self.assertEqual(dn.main(["--notes", str(path), "--version", "v1"]), 0)

    def test_the_next_release_notes_give_an_announcement(self) -> None:
        text = dn.announcement(dn.NEXT.read_text(encoding="utf-8"), "v0.0.0")
        bullets = [line for line in text.splitlines() if line.startswith("- ")]
        self.assertTrue(dn.FEWEST <= len(bullets) <= dn.MOST)

    def test_webhook_message_is_the_announcement_mentioning_nobody(self) -> None:
        text = dn.announcement(NOTES, "v1") + "@everyone"
        message = json.loads(dn.webhook_message(text))
        self.assertEqual(message["content"], text)
        self.assertEqual(message["username"], "Silver Dawn")
        self.assertEqual(message["allowed_mentions"], {"parse": []})

    def test_webhook_message_fits_discord(self) -> None:
        text = "".join(f"- Point number {n} of a very long list.\n" for n in range(200))
        content = json.loads(dn.webhook_message(text))["content"]
        self.assertLessEqual(len(content), dn.DISCORD_MOST)
        self.assertTrue(content.endswith("..."))

    def test_dry_run_on_the_next_release_notes(self) -> None:
        # What CI's release job sends, made from the notes as they are now,
        # without sending it.
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(dn.main(["--notes", str(dn.NEXT), "--version", "v0.0.0-pre.0", "--webhook-json"]), 0)
        message = json.loads(out.getvalue())
        self.assertTrue(message["content"].startswith("**Silver Dawn v0.0.0-pre.0 is out!**"))
        self.assertIn("releases/tag/v0.0.0-pre.0", message["content"])
        self.assertLessEqual(len(message["content"]), dn.DISCORD_MOST)


if __name__ == "__main__":
    unittest.main()
