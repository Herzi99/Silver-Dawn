# The release guard for Silver Dusk (check_silver_dusk_current.py): a newer
# Silver Dusk than the one a release bundles, or a sum that is not its
# archive's, keeps the release from being published. Fake API data only.
import io
import os
import sys
import unittest
from contextlib import redirect_stderr, redirect_stdout

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_silver_dusk_current as guard  # noqa: E402

silver_dusk = guard.silver_dusk
WIN = "a" * 64
LIN = "b" * 64


def release(tag, windows=WIN, linux=LIN, prerelease=False):
    def asset(name, value):
        return {"name": name, "digest": f"sha256:{value}" if value else None}
    return {"tag_name": tag, "prerelease": prerelease, "draft": False,
            "assets": [asset("SilverDusk-Windows.zip", windows), asset("SilverDusk-Linux.tar.gz", linux),
                       asset("SilverDusk_Baukasten.html", "c" * 64)]}


def fake(latest, pinned):
    def get(url, raw=False):
        if url.endswith("/releases/latest"):
            return latest
        if "/releases/tags/" in url:
            return pinned
        raise AssertionError(url)
    return get


def run(argv, get):
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err):
        status = guard.main(argv, get)
    return status, err.getvalue()


class ProblemsTest(unittest.TestCase):
    def setUp(self):
        self.pin = silver_dusk.Pin("v0.2.15Beta", {"windows": WIN, "linux": LIN})

    def test_the_latest_bundled_with_its_sums_passes(self):
        self.assertEqual(guard.problems(self.pin, release("v0.2.15Beta"), release("v0.2.15Beta")), [])

    def test_a_newer_silver_dusk_fails_with_its_versions(self):
        found = guard.problems(self.pin, release("v0.2.16Beta"), release("v0.2.15Beta"))
        self.assertEqual(found, ["Silver Dusk v0.2.16Beta is out but this release bundles v0.2.15Beta: "
                                 "pin it in ci.yml (sd_tag + sha256) first."])

    def test_an_older_latest_one_passes(self):
        self.assertEqual(guard.problems(self.pin, release("v0.2.14Beta"), release("v0.2.15Beta")), [])

    def test_a_wrong_sum_fails_on_either_platform(self):
        for windows, linux, asset in (("d" * 64, LIN, "SilverDusk-Windows.zip"),
                                      (WIN, "d" * 64, "SilverDusk-Linux.tar.gz")):
            found = guard.problems(self.pin, release("v0.2.15Beta"), release("v0.2.15Beta", windows, linux))
            self.assertEqual(len(found), 1)
            self.assertIn(asset, found[0])

    def test_a_missing_archive_or_digest_fails(self):
        pinned = release("v0.2.15Beta")
        pinned["assets"] = pinned["assets"][:1]
        self.assertIn("has no SilverDusk-Linux.tar.gz", guard.problems(self.pin, release("v0.2.15Beta"), pinned)[0])
        found = guard.problems(self.pin, release("v0.2.15Beta"), release("v0.2.15Beta", windows=None))
        self.assertIn("no valid sha256 digest", found[0])

    def test_a_newer_one_and_a_wrong_sum_are_both_named(self):
        found = guard.problems(self.pin, release("v0.2.16Beta"), release("v0.2.15Beta", linux="f" * 64))
        self.assertEqual(len(found), 2)


class MainTest(unittest.TestCase):
    def test_the_pin_in_the_real_ci_yml_is_read(self):
        status, err = run([], fake(release("v0.2.15Beta"), release("v0.2.15Beta")))
        pin = silver_dusk.read_pin(open(silver_dusk.CI_YML, encoding="utf-8").read())
        self.assertEqual(pin.tag[:2], "v0")
        # Fake sums differ from the real pin's: the guard names them.
        self.assertEqual(status, 1)
        self.assertIn("sum", err)

    def test_a_run_given_a_version_is_checked_against_that_version(self):
        argv = ["--tag", "v0.2.16Beta", "--sha-windows", WIN, "--sha-linux", LIN]
        status, err = run(argv, fake(release("v0.2.16Beta"), release("v0.2.16Beta")))
        self.assertEqual((status, err), (0, ""))
        status, err = run(argv, fake(release("v0.2.17Beta"), release("v0.2.16Beta")))
        self.assertEqual(status, 1)
        self.assertIn("v0.2.17Beta is out", err)

    def test_a_latest_prerelease_cannot_be_checked(self):
        argv = ["--tag", "v0.2.16Beta", "--sha-windows", WIN, "--sha-linux", LIN]
        status, err = run(argv, fake(release("v0.2.17Beta", prerelease=True), release("v0.2.16Beta")))
        self.assertEqual(status, 1)

    def test_a_bad_tag_or_sum_given_fails(self):
        get = fake(release("v0.2.16Beta"), release("v0.2.16Beta"))
        self.assertEqual(run(["--tag", "v0.2.16Beta; rm -rf", "--sha-windows", WIN, "--sha-linux", LIN], get)[0], 1)
        self.assertEqual(run(["--tag", "v0.2.16Beta", "--sha-windows", "x", "--sha-linux", LIN], get)[0], 1)


if __name__ == "__main__":
    unittest.main()
