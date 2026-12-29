#!/usr/bin/env python3
"""The Silver Dusk release a Silver Dawn package bundles: resolved, checked,
and brought to the players.

Players get Silver Dusk only inside a Silver Dawn package (the CI workflow
downloads its release archives and checks each one's sha256). So every
Silver Dusk release must be followed by a Silver Dawn release that bundles
it. This script does the parts of that which need GitHub's REST API; only
the standard library is used.

  resolve  (the CI workflow's silver-dusk job) takes the Silver Dusk tag and
           sums given to a run by hand or by the scheduled workflow, else the
           ones pinned in .github/workflows/ci.yml, and checks them: the
           release exists and is published, both platforms' archives are
           there, each with a valid sha256 digest equal to the sum given, and
           its notes can be read. It writes silver-dusk-version.txt and the
           notes for players with a line for every Silver Dusk release since
           the one the latest Silver Dawn release bundles (English and
           German; English marked as such where a release has no German),
           unless the notes name that version already.
  decide   (.github/workflows/silver-dusk-updates.yml) says whether the
           latest published Silver Dusk is newer than the one the latest
           Silver Dawn release bundles, and no release run is under way or
           has failed for it already: then the CI workflow is to be run on
           main with that version.

GITHUB_TOKEN (or GH_TOKEN) is used when set. Exit status 1 names what is wrong.
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parents[2]
CI_YML = ROOT / ".github" / "workflows" / "ci.yml"
SILVER_DUSK = "Herzi99/SilverDusk"
API = "https://api.github.com"

# The release archive of each platform, as the package step downloads it.
ASSETS = {"windows": "SilverDusk-Windows.zip", "linux": "SilverDusk-Linux.tar.gz"}
# The file in each package (and attached to each Silver Dawn release) that
# names the Silver Dusk release bundled.
VERSION_FILE = "silver-dusk-version.txt"
# The CI run's name when it is given a Silver Dusk version (run-name in
# ci.yml): the scheduled check knows its own runs by it.
RUN_TITLE = "Silver Dawn release with Silver Dusk {tag}"
ACTIVE = {"queued", "in_progress", "waiting", "pending", "requested"}

TAG_FORM = re.compile(r"^v\d+(?:\.\d+)*[A-Za-z0-9.\-]*$")
SHA_FORM = re.compile(r"^[0-9a-f]{64}$")
PIN_LINE = re.compile(r"^\s*(sd_tag|sd_sha256_windows|sd_sha256_linux)=(\S+)\s*$", re.M)

Get = Callable[[str], object]


class Problem(Exception):
    """What keeps the run from going on, said in a sentence."""


# --- Versions and the pin -------------------------------------------------------

def version_key(tag: str) -> tuple[int, ...]:
    """v0.2.15Beta -> (0, 2, 15): the numbers of a tag, compared in order
    (trailing zeros left out, so v0.3 and v0.3.0 are the same)."""
    numbers = re.match(r"v?(\d+(?:\.\d+)*)", tag)
    if not numbers:
        raise Problem(f"no version number in the Silver Dusk tag {tag!r}")
    parts = [int(n) for n in numbers.group(1).split(".")]
    while len(parts) > 1 and parts[-1] == 0:
        parts.pop()
    return tuple(parts)


def is_newer(tag: str, than: str) -> bool:
    return version_key(tag) > version_key(than)


def shown(tag: str) -> str:
    """v0.2.15Beta -> 0.2.15, as the notes for players name it."""
    match = re.match(r"v?(\d+(?:\.\d+)*)", tag)
    return match.group(1) if match else tag


class Pin:
    """A Silver Dusk tag and the sha256 of each platform's archive."""

    def __init__(self, tag: str, sums: dict[str, str]):
        self.tag = tag
        self.sums = sums  # "windows" / "linux" -> sha256

    def __eq__(self, other):
        return isinstance(other, Pin) and (self.tag, self.sums) == (other.tag, other.sums)

    def __repr__(self):
        return f"Pin({self.tag!r}, {self.sums!r})"


def read_pin(text: str) -> Pin:
    """The pin in ci.yml: its lines sd_tag=, sd_sha256_windows= and
    sd_sha256_linux= (each once)."""
    found: dict[str, list[str]] = {}
    for name, value in PIN_LINE.findall(text):
        found.setdefault(name, []).append(value)
    for name in ("sd_tag", "sd_sha256_windows", "sd_sha256_linux"):
        if len(set(found.get(name, []))) != 1:
            raise Problem(f"ci.yml must pin {name}= once (found {found.get(name, [])})")
    return checked_pin(found["sd_tag"][0], found["sd_sha256_windows"][0], found["sd_sha256_linux"][0])


def checked_pin(tag: str, windows: str, linux: str) -> Pin:
    if not TAG_FORM.match(tag):
        raise Problem(f"{tag!r} is not a Silver Dusk tag (like v0.2.15Beta)")
    sums = {"windows": windows.strip().lower(), "linux": linux.strip().lower()}
    for platform, value in sums.items():
        if not SHA_FORM.match(value):
            raise Problem(f"the {platform} sum for Silver Dusk {tag} is not a sha256: {value!r}")
    return Pin(tag, sums)


# --- GitHub ---------------------------------------------------------------------------

def github_get(url: str, raw: bool = False):
    headers = {"Accept": "application/vnd.github+json", "X-GitHub-Api-Version": "2022-11-28",
               "User-Agent": "silver-dawn-ci"}
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")
    if token and url.startswith(API):
        headers["Authorization"] = f"Bearer {token}"
    if raw:
        headers["Accept"] = "application/octet-stream"
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=60) as response:
        body = response.read()
    return body.decode("utf-8") if raw else json.loads(body)


def release_digests(release: dict) -> dict[str, str]:
    """Each platform's sha256 from its asset's digest; Problem when an
    archive or a valid digest is missing."""
    by_name = {a.get("name"): a for a in release.get("assets", [])}
    sums = {}
    for platform, name in ASSETS.items():
        asset = by_name.get(name)
        if asset is None:
            raise Problem(f"Silver Dusk {release.get('tag_name')} has no {name}")
        digest = asset.get("digest") or ""
        value = digest[len("sha256:"):] if digest.startswith("sha256:") else ""
        if not SHA_FORM.match(value):
            raise Problem(f"Silver Dusk {release.get('tag_name')}'s {name} has no valid sha256 digest ({digest!r})")
        sums[platform] = value
    return sums


def latest_dusk(get: Get) -> dict:
    """The latest published Silver Dusk release (no prerelease, no draft)."""
    release = get(f"{API}/repos/{SILVER_DUSK}/releases/latest")
    if release.get("prerelease") or release.get("draft"):
        raise Problem(f"GitHub's latest Silver Dusk release {release.get('tag_name')} is not a published one")
    return release


def dusk_releases(get: Get) -> list[dict]:
    """Every published Silver Dusk release, oldest first."""
    found, page = [], 1
    while True:
        batch = get(f"{API}/repos/{SILVER_DUSK}/releases?per_page=100&page={page}")
        found += [r for r in batch if not r.get("draft") and not r.get("prerelease")]
        if len(batch) < 100:
            break
        page += 1
    usable = [r for r in found if re.match(r"v?\d", r.get("tag_name", ""))]
    return sorted(usable, key=lambda r: version_key(r["tag_name"]))


def resolve_release(get: Get, pin: Pin) -> dict:
    """The release of a pin, checked: published, both archives with valid
    digests equal to the pin's sums, and notes that can be read."""
    try:
        release = get(f"{API}/repos/{SILVER_DUSK}/releases/tags/{pin.tag}")
    except urllib.error.HTTPError as error:
        raise Problem(f"Silver Dusk {pin.tag} is not a release ({error})") from error
    if release.get("draft"):
        raise Problem(f"Silver Dusk {pin.tag} is a draft, not published")
    digests = release_digests(release)
    for platform, value in pin.sums.items():
        if digests[platform] != value:
            raise Problem(f"the {platform} sum given for Silver Dusk {pin.tag} is {value}, "
                          f"but its {ASSETS[platform]} has the sha256 {digests[platform]}")
    if not notes_of(release)["en"]:
        raise Problem(f"Silver Dusk {pin.tag}'s release notes have no list of changes that can be read")
    return release


def latest_dawn(get: Get, repository: str) -> dict | None:
    """The latest Silver Dawn release (they are all pre-releases), drafts
    left out; None before the first."""
    for release in get(f"{API}/repos/{repository}/releases?per_page=30"):
        if not release.get("draft"):
            return release
    return None


def bundled_by(get: Get, repository: str, release: dict) -> str:
    """The Silver Dusk tag a Silver Dawn release bundles: its attached
    silver-dusk-version.txt, else (releases made before that file) sd_tag in
    ci.yml at its tag."""
    for asset in release.get("assets", []):
        if asset.get("name") == VERSION_FILE:
            text = get(asset["url"] if "url" in asset else asset["browser_download_url"], raw=True)
            tag = text.strip().split()[0] if text.strip() else ""
            if TAG_FORM.match(tag):
                return tag
            raise Problem(f"{release['tag_name']}'s {VERSION_FILE} names no Silver Dusk tag: {text!r}")
    content = get(f"{API}/repos/{repository}/contents/.github/workflows/ci.yml?ref={release['tag_name']}")
    text = base64.b64decode(content["content"]).decode("utf-8")
    match = re.search(r"^\s*sd_tag=(\S+)\s*$", text, re.M)
    if not match:
        raise Problem(f"{release['tag_name']} names no Silver Dusk version (no {VERSION_FILE}, no sd_tag)")
    return match.group(1)


# --- Release notes -------------------------------------------------------------------

GERMAN_HEADING = re.compile(r"^#+\s*(neu\b|was ist neu|neuerungen|änderungen|deutsch)", re.I)


def notes_of(release: dict) -> dict[str, list[str]]:
    """The short points of a Silver Dusk release's notes, English and German:
    of each bullet its bold title, else its first sentence. A section whose
    heading is German ("## Neu in ...") is the German one; the rest English."""
    points: dict[str, list[str]] = {"en": [], "de": []}
    language = "en"
    for line in (release.get("body") or "").splitlines():
        stripped = line.strip()
        if stripped.startswith("#"):
            language = "de" if GERMAN_HEADING.match(stripped) else "en"
        elif stripped[:2] in ("- ", "* ") and not line[:1].isspace():
            point = short_point(stripped[2:])
            if point:
                points[language].append(point)
    return points


def short_point(text: str) -> str:
    bold = re.match(r"\*\*(.+?)\*\*", text)
    if bold:
        point = bold.group(1).strip().rstrip(":").strip()
    else:
        point = re.split(r"(?<=[.!?])\s", text.strip(), maxsplit=1)[0].rstrip(".")
    point = re.sub(r"[`*]", "", point).strip()
    return point[:157] + "..." if len(point) > 160 else point


# The note's marking of English text in a file of another language.
IN_ENGLISH = {"de": "auf Englisch", "fr": "en anglais", "it": "in inglese", "es": "en inglés"}
NEW_HEADING = {"en": "New", "de": "Neu", "fr": "Nouveau", "it": "Novità", "es": "Nuevo"}
LANGUAGES = ("en", "de", "fr", "it", "es")


def player_line(tag: str, points: dict[str, list[str]], language: str) -> str:
    """One release's line for a language: "Silver Dusk 0.2.16: a; b", the
    English marked as such where there is none in that language."""
    own = points.get(language) if language in ("en", "de") else None
    if own:
        return f"Silver Dusk {shown(tag)}: " + "; ".join(own)
    return f"Silver Dusk {shown(tag)} ({IN_ENGLISH[language]}): " + "; ".join(points["en"])


def names_version(text: str, tag: str) -> bool:
    return re.search(r"Silver Dusk " + re.escape(shown(tag)) + r"(?![\d.]*\d)", text) is not None


def add_to_curated(text: str, lines: list[str], language: str) -> str:
    """docs/whats_new/next.<lang>.md with lines added at the end of its New
    group (the group made, at the top, if there is none)."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import whats_new  # noqa: E402
    rows = text.splitlines()
    start = None
    for i, row in enumerate(rows):
        if row.strip().startswith("#"):
            name = row.strip().lstrip("#").strip().rstrip(":").lower()
            if start is not None:
                break
            if name in whats_new.HEADINGS["new"]:
                start = i
    bullets = [f"- {line}" for line in lines]
    if start is None:
        first = next((i for i, row in enumerate(rows) if row.strip().startswith("#")), len(rows))
        rows[first:first] = [f"## {NEW_HEADING[language]}", ""] + bullets + [""]
    else:
        end = start + 1
        for i in range(start + 1, len(rows)):
            if rows[i].strip().startswith("#"):
                break
            if rows[i].strip():
                end = i + 1
        rows[end:end] = bullets
    return "\n".join(rows) + "\n"


def add_to_description(text: str, english: list[str], german: list[str]) -> str:
    """.github/release-notes-next.md (English, then "---", then German) with
    the lines added after the last point of each half."""
    halves = re.split(r"^---\s*$", text, maxsplit=1, flags=re.M)

    def add(half: str, lines: list[str], word: str) -> str:
        rows = half.splitlines()
        last = max((i for i, row in enumerate(rows) if row.lstrip().startswith(("- ", "* "))), default=None)
        if last is None:
            last = next((i for i, row in enumerate(rows) if row.strip().startswith("#")), -1)
            rows[last + 1:last + 1] = [""] if last >= 0 else []
            last += 1 if last >= 0 else 0
        rows[last + 1:last + 1] = [f"- **{word}:** {line}" for line in lines]
        return "\n".join(rows)

    out = add(halves[0], english, "New")
    if len(halves) > 1:
        out += "\n---" + add(halves[1], german, "Neu")
    return out.rstrip("\n") + "\n"


FRESH_DESCRIPTION = ("## What's new\n\n\nWorks the same with the European (BO5P) and the American (BO5E) ROM.\n\n"
                     "---\n\n## Was ist neu\n\n\n"
                     "Funktioniert gleich mit der europäischen (BO5P) und der amerikanischen (BO5E) ROM.\n")


def since_bundled(releases: list[dict], bundled: str | None, target: str) -> list[dict]:
    """The Silver Dusk releases after the one bundled, up to the target, oldest first."""
    return [r for r in releases
            if (bundled is None or is_newer(r["tag_name"], bundled)) and not is_newer(r["tag_name"], target)]


def write_notes(repo: Path, out: Path, news: list[dict], dawn_tag: str | None) -> list[str]:
    """Writes into `out` the notes files (as in the repository) with a line
    for each release of `news` not named in them yet. A file not changed
    since the latest Silver Dawn release (dawn_tag) holds that release's
    notes still, so its lines start afresh. Returns the versions added."""
    added: list[str] = []
    files = {lang: Path("docs/whats_new") / f"next.{lang}.md" for lang in LANGUAGES}
    files["description"] = Path(".github/release-notes-next.md")
    texts = {}
    for key, name in files.items():
        now = (repo / name).read_text(encoding="utf-8") if (repo / name).is_file() else ""
        if dawn_tag and now and now == git_show(repo, dawn_tag, name):
            now = FRESH_DESCRIPTION if key == "description" else ""
        texts[key] = now
    for release in news:
        tag, points = release["tag_name"], notes_of(release)
        if not points["en"]:
            raise Problem(f"Silver Dusk {tag}'s release notes have no list of changes that can be read")
        if all(names_version(t, tag) for t in texts.values() if t):
            continue
        added.append(tag)
        for lang in LANGUAGES:
            if not names_version(texts[lang], tag):
                texts[lang] = add_to_curated(texts[lang], [player_line(tag, points, lang)], lang)
        if not names_version(texts["description"], tag):
            texts["description"] = add_to_description(
                texts["description"] or FRESH_DESCRIPTION,
                [player_line(tag, points, "en")], [player_line(tag, points, "de")])
    for key, name in files.items():
        target = out / ("release-notes-next.md" if key == "description" else name)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(texts[key], encoding="utf-8")
    return added


def git_show(repo: Path, tag: str, name: Path) -> str | None:
    result = subprocess.run(["git", "-C", str(repo), "show", f"{tag}:{name.as_posix()}"],
                            capture_output=True, text=True, encoding="utf-8")
    return result.stdout if result.returncode == 0 else None


# --- The scheduled check's decision -----------------------------------------------------

def decide(latest: str, bundled: str | None, runs: list[dict]) -> tuple[bool, str]:
    """Whether to run the CI workflow on main with Silver Dusk `latest`, and
    why. runs: the CI workflow's workflow_dispatch runs on main, newest first."""
    if bundled and not is_newer(latest, bundled):
        return False, f"the latest Silver Dawn release bundles Silver Dusk {bundled}, the latest is {latest}"
    for run in runs:
        if run.get("status") in ACTIVE:
            return False, f"a release run is under way ({run.get('html_url')}); looked at again next time"
    title = RUN_TITLE.format(tag=latest)
    for run in runs:
        if run.get("display_title") == title and run.get("conclusion") != "success":
            return False, (f"the release run for Silver Dusk {latest} ended {run.get('conclusion')} "
                           f"({run.get('html_url')}): run the CI workflow again by hand once it is fixed")
    return True, f"Silver Dusk {latest} is out, the latest Silver Dawn release bundles {bundled}"


# --- Commands --------------------------------------------------------------------------

def outputs(path: str | None, values: dict[str, str]) -> None:
    for key, value in values.items():
        print(f"{key}={value}")
    if path:
        with open(path, "a", encoding="utf-8") as f:
            for key, value in values.items():
                f.write(f"{key}={value}\n")


def command_resolve(args, get: Get) -> int:
    if args.tag:
        pin = checked_pin(args.tag, args.sha_windows or "", args.sha_linux or "")
    else:
        pin = read_pin(Path(args.ci_yml).read_text(encoding="utf-8"))
    release = resolve_release(get, pin)
    dawn = latest_dawn(get, args.repository)
    bundled = bundled_by(get, args.repository, dawn) if dawn else None
    news = since_bundled(dusk_releases(get), bundled, pin.tag)
    if all(r["tag_name"] != pin.tag for r in news) and (bundled is None or is_newer(pin.tag, bundled)):
        news.append(release)
    out = Path(args.out)
    added = write_notes(Path(args.repo), out, news, dawn["tag_name"] if dawn else None)
    (out / VERSION_FILE).write_text(pin.tag + "\n", encoding="utf-8")
    print(f"Silver Dusk {pin.tag}: both archives checked against their digests; the latest Silver Dawn release "
          f"{dawn['tag_name'] if dawn else '(none)'} bundles {bundled}; notes added for {added or 'none'}.")
    outputs(args.github_output, {"sd_tag": pin.tag, "sd_sha256_windows": pin.sums["windows"],
                                 "sd_sha256_linux": pin.sums["linux"]})
    return 0


def command_decide(args, get: Get) -> int:
    latest = latest_dusk(get)
    sums = release_digests(latest)
    resolve_release(get, Pin(latest["tag_name"], sums))
    dawn = latest_dawn(get, args.repository)
    bundled = bundled_by(get, args.repository, dawn) if dawn else None
    runs = get(f"{API}/repos/{args.repository}/actions/workflows/ci.yml/runs"
               f"?event=workflow_dispatch&branch=main&per_page=50").get("workflow_runs", [])
    dispatch, why = decide(latest["tag_name"], bundled, runs)
    print(("Run the release: " if dispatch else "Nothing to do: ") + why)
    outputs(args.github_output, {"dispatch": "true" if dispatch else "false", "sd_tag": latest["tag_name"],
                                 "sd_sha256_windows": sums["windows"], "sd_sha256_linux": sums["linux"]})
    return 0


def main(argv: list[str] | None = None, get: Get = github_get) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=["resolve", "decide"])
    parser.add_argument("--repository", default=os.environ.get("GITHUB_REPOSITORY", "Herzi99/Silver-Dawn"))
    parser.add_argument("--github-output", default=os.environ.get("GITHUB_OUTPUT"))
    parser.add_argument("--ci-yml", default=str(CI_YML))
    parser.add_argument("--repo", default=str(ROOT), help="the git checkout, for the notes")
    parser.add_argument("--out", default="silver-dusk-out", help="resolve: where the notes and version file go")
    parser.add_argument("--tag", help="resolve: the Silver Dusk tag given to the run (else the pin)")
    parser.add_argument("--sha-windows")
    parser.add_argument("--sha-linux")
    args = parser.parse_args(argv)
    try:
        return (command_resolve if args.command == "resolve" else command_decide)(args, get)
    except (Problem, urllib.error.URLError) as error:
        print(f"::error::{error}" if os.environ.get("GITHUB_ACTIONS") else f"silver_dusk.py: {error}",
              file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
