#!/usr/bin/env python3
"""Writes the launcher's list of what is new, for the build (C++).

After an update, the launcher shows once what changed since the version the
player had before (src/ui/whats_new.h). The list is built into the program,
so that no network is needed for it, and is made from the same source as the
pre-release's description (release_notes.py): the commits between one
pre-release's tag and the next, with their `Release-Note:` and
`Release-Note-Withdrawn:` trailers.

The program gets one section for each pre-release in the history of the
commit built (the newest kMostSections), and one for the build itself: for a
release build (its label pre.N, whose tag is made only after the build) the
changes since the pre-release before it, for a test build (dev) those since
the newest pre-release. Each entry is one of three kinds, for the list's
groups: new, better or fixed. An entry may say which itself, by starting
with "New:", "Better:" or "Fixed:" (release_notes.py leaves that word out of
the release's description); otherwise it is guessed from its words. Entries
only for the project's developers (tests, the project map, reverted
commits, work in progress) are left out. When the version of Silver Dusk's
mod kit that the packages carry changed (sd_tag in the CI workflow), the
section says so.

The file is written only when what it holds changed, so a build without new
commits compiles nothing again. Without git (a source archive), or without
an earlier pre-release, the list is empty, and the launcher shows nothing.

Only the standard library and git are used.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import release_notes  # noqa: E402

# The newest sections built in: a player who skipped more versions than
# this sees the changes of these.
MOST_SECTIONS = 12
# Entries for the developers, not for players.
DEVELOPER_ONLY = re.compile(
    r"^(Revert\b|Tests?:|Project map:|Releases?:|Locales:|CI\b|README\b|Docs?:|--)|"
    r"\((temporary|work in progress)\)|\bthe tests?\b|std::|\bcomments\b",
    re.IGNORECASE)
FIXED_WORDS = re.compile(
    r"\b(fix(es|ed)?|no longer|crash(es)?|bug|wrong(ly)?|broken|again|never|not twice|no stop|hang(s)?|"
    r"stuck|left in|take out|instead of)\b", re.IGNORECASE)
BETTER_WORDS = re.compile(
    r"\b(by default|look|faster|quicker|smooth(er)?|more|less|better|tidy|tidier|rounder|wrapped|always|"
    r"in place|everywhere|also|too|now|clearer|bigger|smaller)\b", re.IGNORECASE)
SD_TAG = re.compile(r"^\s*sd_tag=(\S+)\s*$", re.MULTILINE)
THIS_BUILD = 0x7FFFFFFF  # ui::kThisBuild: the section of a test build.


class Section(NamedTuple):
    number: int      # The pre-release's run number; THIS_BUILD for a test build.
    tag: str         # Its tag; empty for a test build.
    entries: list[tuple[str, str]]  # (kind, text), kind "new", "better" or "fixed".


def classify(entry: str) -> tuple[str, str]:
    """The entry's kind and its text without the word that names it."""
    kind, text = release_notes.split_kind(entry)
    if kind:
        # "Fixed: the title ..." is listed as "The title ...".
        return kind, text[:1].upper() + text[1:]
    if FIXED_WORDS.search(text):
        return "fixed", text
    if BETTER_WORDS.search(text):
        return "better", text
    return "new", text


def for_players(entries: list[str]) -> list[tuple[str, str]]:
    return [classify(e) for e in entries if not DEVELOPER_ONLY.search(e)]


def try_git(repo: Path, *args: str) -> str | None:
    try:
        return release_notes.git(repo, *args)
    except (OSError, subprocess.CalledProcessError):
        return None


def mod_kit_version(repo: Path, commit: str) -> str | None:
    text = try_git(repo, "show", f"{commit}:.github/workflows/ci.yml")
    match = SD_TAG.search(text) if text else None
    return match.group(1) if match else None


def section(repo: Path, number: int, tag: str, since: str, until: str) -> Section:
    entries = for_players(release_notes.changes(repo, since, until))
    before, after = mod_kit_version(repo, since), mod_kit_version(repo, until)
    if after and before and after != before:
        entries.append(("better", f"Silver Dusk's mod kit: version {after}"))
    return Section(number, tag, entries)


def in_history(repo: Path, head: str, tag: str) -> str | None:
    """The commit of `head`'s history that stands for `tag` (itself, or one
    with the same files, if the history was rewritten)."""
    commit = try_git(repo, "rev-parse", f"{tag}^{{commit}}")
    if commit is None:
        return None
    commit = commit.strip()
    if subprocess.run(["git", "-C", str(repo), "merge-base", "--is-ancestor", commit, head],
                      capture_output=True).returncode == 0:
        return commit
    tree = release_notes.git(repo, "rev-parse", f"{tag}^{{tree}}").strip()
    for line in release_notes.git(repo, "log", "--format=%H %T", head).splitlines():
        sha, files = line.split()
        if files == tree:
            return sha
    return None


def sections(repo: Path, head: str, version: str, build_id: str) -> list[Section]:
    """Newest first."""
    if try_git(repo, "rev-parse", "--verify", f"{head}^{{commit}}") is None:
        return []
    own = re.fullmatch(r"pre\.(\d+)", build_id)
    own_number = int(own.group(1)) if own else THIS_BUILD
    own_tag = f"v{version}-pre.{own_number}" if own else "dev"
    found: list[Section] = []
    # The build's own section, unless it is a pre-release tagged already
    # (a build of an older release again), which is listed with the others.
    tags = []
    for name in (try_git(repo, "tag", "--list", "v*") or "").split():
        match = release_notes.TAG_PATTERN.match(name)
        if match and int(match.group(1)) <= own_number:
            tags.append((int(match.group(1)), name))
    tags.sort(reverse=True)
    if not any(n == own_number for n, _ in tags):
        previous = release_notes.previous_release(repo, head, own_tag)
        if previous:
            built = section(repo, own_number, own_tag if own else "", previous.commit, head)
            if built.entries:
                found.append(built)
    for number, name in tags:
        if len(found) >= MOST_SECTIONS:
            break
        commit = in_history(repo, head, name)
        if commit is None:
            continue
        previous = release_notes.previous_release(repo, commit, name)
        if previous is None:
            break  # The first pre-release: what came before it is not listed.
        found.append(section(repo, number, name, previous.commit, commit))
    return found


def cpp_string(text: str) -> str:
    out = []
    for ch in text:
        if ch in '"\\':
            out.append("\\" + ch)
        elif ch == "\n":
            out.append(" ")
        elif ord(ch) < 0x20:
            continue
        else:
            out.append(ch)
    return '"' + "".join(out) + '"'


def render(found: list[Section]) -> str:
    kinds = {"new": "ChangeKind::New", "better": "ChangeKind::Better", "fixed": "ChangeKind::Fixed"}
    lines = [
        "// Generated by tools/release/whats_new.py at build time; do not edit.",
        '#include "ui/whats_new.h"',
        "",
        "namespace bd::ui {",
        "namespace {",
        "",
    ]
    for i, s in enumerate(found):
        lines.append(f"const Change kChanges{i}[] = {{")
        lines += [f"    {{{kinds[k]}, {cpp_string(t)}}}," for k, t in s.entries] or ["    {ChangeKind::New, nullptr},"]
        lines.append("};")
    lines.append("const NotesSection kSections[] = {")
    for i, s in enumerate(found):
        count = len(s.entries)
        lines.append(f"    {{{s.number}, {cpp_string(s.tag)}, kChanges{i}, {count}}},")
    if not found:
        lines.append("    {0, \"\", nullptr, 0},")
    lines += [
        "};",
        "",
        "}  // namespace",
        "",
        "std::span<const NotesSection> embedded_release_notes() {",
        f"  return std::span<const NotesSection>(kSections, {len(found)});",
        "}",
        "",
        "}  // namespace bd::ui",
        "",
    ]
    return "\n".join(lines)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--repo", type=Path, default=Path("."), help="the git checkout")
    parser.add_argument("--head", default="HEAD", help="the commit being built")
    parser.add_argument("--version", required=True, help="the project's version, such as 0.1.0")
    parser.add_argument("--build-id", default="dev", help="the build's label: dev, or pre.N for a release")
    parser.add_argument("--out", type=Path, required=True, help="the C++ file to write")
    args = parser.parse_args(argv)
    try:
        found = sections(args.repo, args.head, args.version, args.build_id)
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"whats_new.py: no list of changes ({error})", file=sys.stderr)
        found = []
    text = render(found)
    if not args.out.exists() or args.out.read_text(encoding="utf-8") != text:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
