#!/usr/bin/env python3
"""Refuses a Silver Dawn release that leaves out the latest Silver Dusk.

Players get Silver Dusk only inside a Silver Dawn package: the CI workflow
downloads the Silver Dusk release a run bundles (the tag and sums given to
the run, else sd_tag and its sums pinned in .github/workflows/ci.yml) and
checks each archive's sha256. A Silver Dusk release that is not bundled
never reaches a player. This check, at the start of the release job, before
anything is published, compares the release bundled with the latest
published Silver Dusk release (prereleases and drafts left out), through
GitHub's REST API (tools/release/silver_dusk.py). It fails when

  - a newer Silver Dusk is out than the one bundled;
  - a sum bundled is not the sha256 digest of its release archive, or an
    archive or its digest is missing.

GITHUB_TOKEN (or GH_TOKEN) is used when set. Exit status 1 names what is wrong.
"""

from __future__ import annotations

import argparse
import os
import sys
import urllib.error
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "release"))
import silver_dusk  # noqa: E402


def problems(pin: silver_dusk.Pin, latest: dict, pinned_release: dict) -> list[str]:
    """What keeps a release from being published, empty when nothing does."""
    found = []
    if silver_dusk.is_newer(latest["tag_name"], pin.tag):
        found.append(f"Silver Dusk {latest['tag_name']} is out but this release bundles {pin.tag}: "
                     f"pin it in ci.yml (sd_tag + sha256) first.")
    try:
        digests = silver_dusk.release_digests(pinned_release)
    except silver_dusk.Problem as problem:
        return found + [str(problem)]
    for platform, value in sorted(pin.sums.items()):
        if digests[platform] != value:
            found.append(f"this release bundles {silver_dusk.ASSETS[platform]} of Silver Dusk {pin.tag} with the "
                         f"sum {value}, but the release archive's sha256 is {digests[platform]}.")
    return found


def main(argv: list[str] | None = None, get=silver_dusk.github_get) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--ci-yml", default=str(silver_dusk.CI_YML))
    parser.add_argument("--tag", help="the Silver Dusk tag the run bundles (else the pin in ci.yml)")
    parser.add_argument("--sha-windows")
    parser.add_argument("--sha-linux")
    args = parser.parse_args(argv)
    try:
        if args.tag:
            pin = silver_dusk.checked_pin(args.tag, args.sha_windows or "", args.sha_linux or "")
        else:
            pin = silver_dusk.read_pin(Path(args.ci_yml).read_text(encoding="utf-8"))
        latest = silver_dusk.latest_dusk(get)
        pinned = get(f"{silver_dusk.API}/repos/{silver_dusk.SILVER_DUSK}/releases/tags/{pin.tag}")
    except (silver_dusk.Problem, urllib.error.URLError) as error:
        found = [f"Silver Dusk's releases could not be checked: {error}"]
    else:
        found = problems(pin, latest, pinned)
    for problem in found:
        print(f"::error::{problem}" if os.environ.get("GITHUB_ACTIONS") else problem, file=sys.stderr)
    if not found:
        print(f"Silver Dusk {pin.tag} is bundled, the latest release, with the sums of its archives.")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
