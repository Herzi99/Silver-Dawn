#!/usr/bin/env python3
"""Prints a short announcement of a Silver Dawn release for Discord.

It reads the notes written for players, either those of the next release
(.github/release-notes-next.md, the default) or those of a published release,
and prints a few short lines to paste in a channel: the version, the download
link and three to six points taken from the notes' list of what is new.

    python3 tools/discord_note.py                          # the next release's notes
    python3 tools/discord_note.py --version v0.1.0-pre.440
    python3 tools/discord_note.py --notes notes.md --version v0.1.0-pre.436
    python3 tools/discord_note.py --tag v0.1.0-pre.436     # a published release's notes, from GitHub
    python3 tools/discord_note.py --notes release-notes.md --version v0.1.0-pre.440 --webhook-json

With --webhook-json it prints the message a Discord webhook takes (JSON: the
announcement as its content, sent as "Silver Dawn", mentioning nobody), which
the release job of CI sends to the channel. It only prints: it never sends.

Only the English part of the notes is read (the German part after the first
"---" line is left out). Only the standard library is used.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NEXT = ROOT / ".github/release-notes-next.md"
REPOSITORY = "Herzi99/Silver-Dawn"
MOST = 6
FEWEST = 3
LONGEST = 180
# Discord takes at most this many characters in a message's content.
DISCORD_MOST = 2000

# Said in every announcement when the notes have fewer than three points:
# what an update does for every player, true of every release.
ALWAYS = [
    "Works the same with the European (BO5P) and the US (BO5E) ROM.",
    "Already have Silver Dawn? Hit Update now in the launcher, your saves and mods stay.",
    "Found a bug? Report a problem in the launcher, and attach the log.",
]


def english_part(notes: str) -> str:
    """The notes up to the first line of three dashes: the English part."""
    lines = []
    for line in notes.splitlines():
        if line.strip() == "---":
            break
        lines.append(line)
    return "\n".join(lines)


def whats_new(notes: str) -> str:
    """The part under the heading "What's new", or the whole English part if there is none."""
    text = english_part(notes)
    match = re.search(r"^#+\s*What.s new\s*$", text, re.IGNORECASE | re.MULTILINE)
    if match is None:
        return text
    rest = text[match.end():]
    end = re.search(r"^##\s", rest, re.MULTILINE)  # The next heading of the same level ends it.
    return rest[: end.start()] if end else rest


def plain(text: str) -> str:
    """Markdown made plain: no bold, no code marks, links as their text."""
    text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", text)
    text = text.replace("**", "").replace("__", "").replace("`", "")
    return re.sub(r"\s+", " ", text).strip()


def shorten(text: str) -> str:
    """A point cut to its first sentence and, if still long, without its asides in brackets and to
    LONGEST characters at a word's end."""
    kind = ""
    match = re.match(r"(New|Better|Fixed):\s*", text)
    if match:
        kind, text = match.group(0), text[match.end():]
    sentence = re.split(r"(?<=[.!?])\s+(?=[A-Z])", text, maxsplit=1)[0]
    if len(kind) + len(sentence) > LONGEST:  # Asides in brackets go first.
        sentence = re.sub(r"\s*\([^()]*\)", "", sentence)
    if len(kind) + len(sentence) > LONGEST:
        cut = sentence[: LONGEST - len(kind) - 3].rsplit(" ", 1)[0].rstrip(",;:(")
        sentence = cut + "..."
    return kind + sentence


def points(notes: str) -> list[str]:
    """The notes' points for players, each shortened, at most MOST of them."""
    found = []
    for line in whats_new(notes).splitlines():
        match = re.match(r"\s*[-*]\s+(.*)", line)
        if match:
            point = shorten(plain(match.group(1)))
            if point and point not in found:
                found.append(point)
    found = found[:MOST]
    for line in ALWAYS:
        if len(found) >= FEWEST:
            break
        found.append(line)
    return found


def download_link(tag: str | None, repository: str = REPOSITORY) -> str:
    if tag:
        return f"https://github.com/{repository}/releases/tag/{tag}"
    return f"https://github.com/{repository}/releases/latest"


def announcement(notes: str, version: str | None, repository: str = REPOSITORY) -> str:
    title = f"**Silver Dawn {version} is out!**" if version else "**A new Silver Dawn is out!**"
    lines = [title, ""]
    lines += [f"- {p}" for p in points(notes)]
    lines += ["", f"Download: <{download_link(version, repository)}>"]
    return "\n".join(lines) + "\n"


def webhook_message(text: str) -> str:
    """A Discord webhook's message (JSON) with `text` as its content: sent as "Silver Dawn", and
    no @everyone or other mention however the notes are worded. Cut to Discord's longest."""
    if len(text) > DISCORD_MOST:
        text = text[: DISCORD_MOST - 4].rsplit("\n", 1)[0] + "\n..."
    return json.dumps({"username": "Silver Dawn", "content": text, "allowed_mentions": {"parse": []}},
                      ensure_ascii=False)


def published_notes(tag: str, repository: str = REPOSITORY) -> str:
    """The description of a published release, from GitHub's API."""
    url = f"https://api.github.com/repos/{repository}/releases/tags/{tag}"
    request = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json",
                                                   "User-Agent": "silver-dawn-discord-note"})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response).get("body") or ""


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--notes", type=Path, help="notes to read (default: .github/release-notes-next.md)")
    source.add_argument("--tag", help="read the notes of this published release from GitHub")
    parser.add_argument("--version", help="the version to announce (default: the tag, if one is given)")
    parser.add_argument("--repository", default=REPOSITORY)
    parser.add_argument("--webhook-json", action="store_true",
                        help="print the message as a Discord webhook takes it (JSON), not as text")
    args = parser.parse_args(argv)

    if args.tag:
        notes = published_notes(args.tag, args.repository)
    else:
        notes = (args.notes or NEXT).read_text(encoding="utf-8")
    version = args.version or args.tag
    text = announcement(notes, version, args.repository)
    sys.stdout.write(webhook_message(text) + "\n" if args.webhook_json else text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
