# The Silver Dusk release a Silver Dawn package bundles (silver_dusk.py):
# the pin, the checks of a release, the notes for players and the scheduled
# check's decision. Fake API data only; no network.
import base64
import io
import shutil
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import silver_dusk  # noqa: E402

WIN, LIN = "a" * 64, "b" * 64
BODY = """## What's new in {v} Beta

- **The Endless Wall in daylight after the end:** with "Open after the end" on, the wall keeps no purple sky.
- **Mod export for other patchers:** next to "Save patch" there is "Export as file package".
  A second line of the same point.

## Neu in {v} Beta

- **Die Endlose Mauer bei Tageslicht nach dem Ende:** Ist „Nach dem Ende offen" eingeschaltet, ...
- **Mod-Export für andere Patcher:** Neben „Patch speichern" gibt es ...
"""


def dusk(tag, windows=WIN, linux=LIN, body=None, prerelease=False, draft=False):
    def asset(name, value):
        return {"name": name, "digest": f"sha256:{value}" if value else None}
    version = silver_dusk.shown(tag)
    return {"tag_name": tag, "prerelease": prerelease, "draft": draft,
            "body": BODY.format(v=version) if body is None else body,
            "assets": [asset("SilverDusk-Windows.zip", windows), asset("SilverDusk-Linux.tar.gz", linux)]}


def dawn(tag, bundles=None):
    assets = [{"name": "silver-dawn-windows-x86_64.zip"}]
    if bundles:
        assets.append({"name": "silver-dusk-version.txt", "url": f"https://api.github.com/assets/{tag}"})
    return {"tag_name": tag, "draft": False, "assets": assets, "_bundles": bundles}


class Fake:
    """GitHub, as the tests need it."""

    def __init__(self, dusks, dawns, runs=(), ci_at=None):
        self.dusks, self.dawns, self.runs, self.ci_at = list(dusks), list(dawns), list(runs), ci_at or {}

    def __call__(self, url, raw=False):
        if url.endswith("/SilverDusk/releases/latest"):
            return max((r for r in self.dusks if not r["prerelease"] and not r["draft"]),
                       key=lambda r: silver_dusk.version_key(r["tag_name"]))
        if "/SilverDusk/releases/tags/" in url:
            tag = url.rsplit("/", 1)[1]
            for r in self.dusks:
                if r["tag_name"] == tag:
                    return r
            raise silver_dusk.urllib.error.HTTPError(url, 404, "Not Found", {}, None)
        if "/SilverDusk/releases?" in url:
            return self.dusks if "page=1" in url else []
        if "/Silver-Dawn/releases?" in url:
            return self.dawns
        if "/assets/" in url and raw:
            tag = url.rsplit("/", 1)[1]
            return next(d["_bundles"] for d in self.dawns if d["tag_name"] == tag) + "\n"
        if "/contents/.github/workflows/ci.yml?ref=" in url:
            text = f"          sd_tag={self.ci_at[url.rsplit('=', 1)[1]]}\n"
            return {"content": base64.b64encode(text.encode()).decode()}
        if "/actions/workflows/ci.yml/runs" in url:
            return {"workflow_runs": self.runs}
        raise AssertionError(url)


PIN_TEXT = f"""
          sd_tag=v0.2.15Beta
          sd_sha256_windows={WIN}
          sd_sha256_linux={LIN}
"""


class PinTest(unittest.TestCase):
    def test_the_pin_is_read(self):
        pin = silver_dusk.read_pin(PIN_TEXT)
        self.assertEqual(pin, silver_dusk.Pin("v0.2.15Beta", {"windows": WIN, "linux": LIN}))

    def test_the_real_ci_yml_has_a_pin(self):
        pin = silver_dusk.read_pin(silver_dusk.CI_YML.read_text(encoding="utf-8"))
        self.assertTrue(silver_dusk.TAG_FORM.match(pin.tag))

    def test_a_missing_or_doubled_line_is_refused(self):
        with self.assertRaises(silver_dusk.Problem):
            silver_dusk.read_pin(PIN_TEXT.replace(f"sd_sha256_linux={LIN}", ""))
        with self.assertRaises(silver_dusk.Problem):
            silver_dusk.read_pin(PIN_TEXT + "          sd_tag=v0.2.16Beta\n")

    def test_tags_and_sums_given_are_checked(self):
        for tag, windows in (("v0.2.16Beta x", WIN), ("0.2.16", WIN), ("$(id)", WIN), ("v0.2.16Beta", "abc")):
            with self.assertRaises(silver_dusk.Problem):
                silver_dusk.checked_pin(tag, windows, LIN)

    def test_versions_compare_as_numbers(self):
        self.assertTrue(silver_dusk.is_newer("v0.2.100Beta", "v0.2.99Beta"))
        self.assertTrue(silver_dusk.is_newer("v0.3", "v0.2.15Beta"))
        self.assertFalse(silver_dusk.is_newer("v0.3.0", "v0.3"))
        self.assertFalse(silver_dusk.is_newer("v0.2.15", "v0.2.15Beta"))
        self.assertEqual(silver_dusk.shown("v0.2.15Beta"), "0.2.15")


class ResolveTest(unittest.TestCase):
    def test_a_release_with_matching_digests_and_notes(self):
        get = Fake([dusk("v0.2.15Beta")], [])
        release = silver_dusk.resolve_release(get, silver_dusk.Pin("v0.2.15Beta", {"windows": WIN, "linux": LIN}))
        self.assertEqual(release["tag_name"], "v0.2.15Beta")

    def test_what_fails(self):
        pin = silver_dusk.Pin("v0.2.15Beta", {"windows": WIN, "linux": LIN})
        for release in (dusk("v0.2.15Beta", windows=None),            # no digest
                        dusk("v0.2.15Beta", linux="c" * 64),           # another sum
                        dusk("v0.2.15Beta", body="Nothing listed."),   # no readable notes
                        dusk("v0.2.15Beta", draft=True)):
            with self.assertRaises(silver_dusk.Problem):
                silver_dusk.resolve_release(Fake([release], []), pin)
        with self.assertRaises(silver_dusk.Problem):
            silver_dusk.resolve_release(Fake([], []), pin)  # no such release

    def test_the_bundled_version_from_the_file_or_from_ci_yml(self):
        get = Fake([], [dawn("v0.1.0-pre.480", "v0.2.15Beta")], ci_at={"v0.1.0-pre.478": "v0.2.14Beta"})
        self.assertEqual(silver_dusk.bundled_by(get, "Herzi99/Silver-Dawn", dawn("v0.1.0-pre.480", "v0.2.15Beta")),
                         "v0.2.15Beta")
        self.assertEqual(silver_dusk.bundled_by(get, "Herzi99/Silver-Dawn", dawn("v0.1.0-pre.478")), "v0.2.14Beta")


class NotesTest(unittest.TestCase):
    def test_points_in_english_and_german(self):
        points = silver_dusk.notes_of(dusk("v0.2.15Beta"))
        self.assertEqual(points["en"], ["The Endless Wall in daylight after the end", "Mod export for other patchers"])
        self.assertEqual(points["de"], ["Die Endlose Mauer bei Tageslicht nach dem Ende", "Mod-Export für andere Patcher"])

    def test_without_german_the_english_is_marked(self):
        points = silver_dusk.notes_of(dusk("v0.2.16Beta", body="## What's new\n\n- Faster saving. More text.\n"))
        self.assertEqual(points, {"en": ["Faster saving"], "de": []})
        self.assertEqual(silver_dusk.player_line("v0.2.16Beta", points, "en"), "Silver Dusk 0.2.16: Faster saving")
        self.assertEqual(silver_dusk.player_line("v0.2.16Beta", points, "de"),
                         "Silver Dusk 0.2.16 (auf Englisch): Faster saving")
        self.assertEqual(silver_dusk.player_line("v0.2.16Beta", points, "fr"),
                         "Silver Dusk 0.2.16 (en anglais): Faster saving")

    def test_a_version_named_is_found_exactly(self):
        self.assertTrue(silver_dusk.names_version("- Silver Dusk 0.2.15: the wall.", "v0.2.15Beta"))
        self.assertFalse(silver_dusk.names_version("- Silver Dusk 0.2.15: the wall.", "v0.2.1Beta"))
        self.assertFalse(silver_dusk.names_version("- Silver Dusk 0.2.150: x", "v0.2.15Beta"))

    def test_lines_go_to_the_end_of_the_new_group(self):
        text = "<!-- c -->\n\n## New\n\n- One.\n- Two.\n\n## Fixed\n\n- Three.\n"
        out = silver_dusk.add_to_curated(text, ["Silver Dusk 0.2.16: x"], "en")
        self.assertEqual(out, "<!-- c -->\n\n## New\n\n- One.\n- Two.\n- Silver Dusk 0.2.16: x\n\n## Fixed\n\n- Three.\n")
        out = silver_dusk.add_to_curated("## Behoben\n\n- Drei.\n", ["Silver Dusk 0.2.16: x"], "de")
        self.assertTrue(out.startswith("## Neu\n\n- Silver Dusk 0.2.16: x\n\n## Behoben"))
        self.assertEqual(silver_dusk.add_to_curated("", ["y"], "it"), "## Novità\n\n- y\n\n")

    def test_the_description_gets_a_line_in_each_half(self):
        text = "## What's new\n\n- **New:** a\n\nWorks the same.\n\n---\n\n## Was ist neu\n\n- **Neu:** b\n\nGleich.\n"
        out = silver_dusk.add_to_description(text, ["Silver Dusk 0.2.16: x"], ["Silver Dusk 0.2.16: y"])
        self.assertIn("- **New:** a\n- **New:** Silver Dusk 0.2.16: x\n\nWorks", out)
        self.assertIn("- **Neu:** b\n- **Neu:** Silver Dusk 0.2.16: y\n\nGleich", out)
        fresh = silver_dusk.add_to_description(silver_dusk.FRESH_DESCRIPTION, ["e"], ["d"])
        self.assertIn("## What's new\n\n- **New:** e\n", fresh)
        self.assertIn("## Was ist neu\n\n- **Neu:** d\n", fresh)

    def test_the_releases_since_the_one_bundled(self):
        releases = [dusk(t) for t in ("v0.2.13Beta", "v0.2.14Beta", "v0.2.15Beta", "v0.2.16Beta")]
        self.assertEqual([r["tag_name"] for r in silver_dusk.since_bundled(releases, "v0.2.13Beta", "v0.2.15Beta")],
                         ["v0.2.14Beta", "v0.2.15Beta"])
        self.assertEqual(silver_dusk.since_bundled(releases, "v0.2.16Beta", "v0.2.16Beta"), [])


class WriteNotesTest(unittest.TestCase):
    def setUp(self):
        self.repo = Path(tempfile.mkdtemp())
        self.out = self.repo / "out"
        self.git("init", "-q")
        for lang in silver_dusk.LANGUAGES:
            self.write(f"docs/whats_new/next.{lang}.md", f"## {silver_dusk.NEW_HEADING[lang]}\n\n- Old.\n")
        self.write(".github/release-notes-next.md", silver_dusk.add_to_description(
            silver_dusk.FRESH_DESCRIPTION, ["Old."], ["Alt."]))
        self.git("add", ".")
        self.git("-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", "release")
        self.git("tag", "v0.1.0-pre.9")

    def tearDown(self):
        shutil.rmtree(self.repo)

    def git(self, *args):
        subprocess.run(["git", "-C", str(self.repo), *args], check=True, capture_output=True)

    def write(self, name, text):
        (self.repo / name).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / name).write_text(text, encoding="utf-8")

    def read(self, name):
        return (self.out / name).read_text(encoding="utf-8")

    def test_unchanged_notes_start_afresh_with_every_release_since(self):
        news = [dusk("v0.2.16Beta"), dusk("v0.2.17Beta", body="## What's new\n\n- **Faster:** yes\n")]
        added = silver_dusk.write_notes(self.repo, self.out, news, "v0.1.0-pre.9")
        self.assertEqual(added, ["v0.2.16Beta", "v0.2.17Beta"])
        en = self.read("docs/whats_new/next.en.md")
        self.assertNotIn("Old.", en)
        self.assertIn("- Silver Dusk 0.2.16: The Endless Wall in daylight after the end; Mod export for other patchers", en)
        self.assertIn("- Silver Dusk 0.2.17: Faster", en)
        de = self.read("docs/whats_new/next.de.md")
        self.assertIn("- Silver Dusk 0.2.16: Die Endlose Mauer bei Tageslicht nach dem Ende; Mod-Export", de)
        self.assertIn("- Silver Dusk 0.2.17 (auf Englisch): Faster", de)
        self.assertIn("- Silver Dusk 0.2.17 (en inglés): Faster", self.read("docs/whats_new/next.es.md"))
        description = self.read("release-notes-next.md")
        self.assertNotIn("Old.", description)
        self.assertIn("- **New:** Silver Dusk 0.2.17: Faster", description)
        self.assertIn("- **Neu:** Silver Dusk 0.2.17 (auf Englisch): Faster", description)

    def test_notes_written_since_are_kept_and_a_version_named_is_not_added_twice(self):
        self.write("docs/whats_new/next.en.md", "## New\n\n- Fresh.\n- Silver Dusk 0.2.16: the wall by hand.\n")
        added = silver_dusk.write_notes(self.repo, self.out, [dusk("v0.2.16Beta")], "v0.1.0-pre.9")
        self.assertEqual(added, ["v0.2.16Beta"])  # the other files do not name it yet
        en = self.read("docs/whats_new/next.en.md")
        self.assertEqual(en.count("Silver Dusk 0.2.16"), 1)
        self.assertIn("Fresh.", en)

    def test_nothing_is_added_where_every_file_names_the_version(self):
        for lang in silver_dusk.LANGUAGES:
            self.write(f"docs/whats_new/next.{lang}.md", "## New\n\n- Silver Dusk 0.2.16: by hand.\n")
        self.write(".github/release-notes-next.md", "## What's new\n\n- Silver Dusk 0.2.16: by hand.\n")
        self.assertEqual(silver_dusk.write_notes(self.repo, self.out, [dusk("v0.2.16Beta")], "v0.1.0-pre.9"), [])
        self.assertEqual(self.read("docs/whats_new/next.fr.md"), "## New\n\n- Silver Dusk 0.2.16: by hand.\n")

    def test_resolve_writes_the_version_file_and_the_outputs(self):
        get = Fake([dusk("v0.2.14Beta"), dusk("v0.2.15Beta"), dusk("v0.2.16Beta")],
                   [dawn("v0.1.0-pre.9")], ci_at={"v0.1.0-pre.9": "v0.2.14Beta"})
        outputs = self.repo / "github-output"
        args = ["resolve", "--repository", "Herzi99/Silver-Dawn", "--repo", str(self.repo), "--out", str(self.out),
                "--tag", "v0.2.16Beta", "--sha-windows", WIN, "--sha-linux", LIN, "--github-output", str(outputs)]
        with redirect_stdout(io.StringIO()):
            self.assertEqual(silver_dusk.main(args, get), 0)
        self.assertEqual(self.read("silver-dusk-version.txt"), "v0.2.16Beta\n")
        self.assertIn(f"sd_sha256_linux={LIN}", outputs.read_text())
        en = self.read("docs/whats_new/next.en.md")
        self.assertIn("Silver Dusk 0.2.15", en)
        self.assertIn("Silver Dusk 0.2.16", en)
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            self.assertEqual(silver_dusk.main([LIN if a == WIN else a for a in args], get), 1)


class DecideTest(unittest.TestCase):
    def test_a_newer_silver_dusk_is_released(self):
        self.assertTrue(silver_dusk.decide("v0.2.16Beta", "v0.2.15Beta", [])[0])
        self.assertTrue(silver_dusk.decide("v0.2.16Beta", None, [])[0])

    def test_nothing_when_it_is_bundled_already(self):
        self.assertFalse(silver_dusk.decide("v0.2.15Beta", "v0.2.15Beta", [])[0])
        self.assertFalse(silver_dusk.decide("v0.2.14Beta", "v0.2.15Beta", [])[0])

    def test_nothing_while_a_release_run_is_under_way(self):
        for status in ("queued", "in_progress", "waiting", "pending"):
            self.assertFalse(silver_dusk.decide("v0.2.16Beta", "v0.2.15Beta", [{"status": status}])[0])

    def test_a_failed_run_for_that_version_is_not_tried_again_by_itself(self):
        title = silver_dusk.RUN_TITLE.format(tag="v0.2.16Beta")
        failed = {"status": "completed", "conclusion": "failure", "display_title": title}
        self.assertFalse(silver_dusk.decide("v0.2.16Beta", "v0.2.15Beta", [failed])[0])
        older = dict(failed, display_title=silver_dusk.RUN_TITLE.format(tag="v0.2.15Beta"))
        self.assertTrue(silver_dusk.decide("v0.2.16Beta", "v0.2.15Beta", [older])[0])

    def test_decide_says_so_in_the_outputs(self):
        get = Fake([dusk("v0.2.15Beta"), dusk("v0.2.16Beta"), dusk("v0.2.17Beta", prerelease=True)],
                   [dawn("v0.1.0-pre.480", "v0.2.15Beta")])
        with tempfile.NamedTemporaryFile("r", suffix=".txt") as outputs:
            with redirect_stdout(io.StringIO()):
                self.assertEqual(silver_dusk.main(["decide", "--github-output", outputs.name], get), 0)
            text = outputs.read()
        self.assertIn("dispatch=true", text)
        self.assertIn("sd_tag=v0.2.16Beta", text)
        self.assertIn(f"sd_sha256_windows={WIN}", text)

    def test_decide_fails_on_a_latest_release_without_digests(self):
        get = Fake([dusk("v0.2.16Beta", linux=None)], [dawn("v0.1.0-pre.480", "v0.2.15Beta")])
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            self.assertEqual(silver_dusk.main(["decide", "--github-output", ""], get), 1)


if __name__ == "__main__":
    unittest.main()
