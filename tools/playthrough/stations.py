#!/usr/bin/env python3
"""The stations of a test run through the whole game, and a run of them.

A station is a place in the game (its area number) and the steps played
there from a save made at that place: load it (party, HUD, the Psynergy
wheel's Psynergy), quick heal, cast from the Psynergy wheel, the status
and the menu, walk (through a door or an exit where the station has one),
a battle where the place has enemies, save, and load that save again.

    tools/playthrough/stations.py write OUTDIR
        writes the steps file of every station (NAME.json)

    tools/playthrough/stations.py run --list LIST --binary build/silver-dawn \\
        --rom-eu BO5P.nds --rom-us BO5E.nds --out OUTDIR [--only NAME ...]
        plays every station of LIST with both ROMs, one run after the other,
        and prints a table of PASS and FAIL (station x release x step)

LIST is a text file of your own, one station a line: its name, then the
save made there (a path), then optionally a label for the table, e.g.

    tueftler   /path/to/saves/at-the-inventors-shop.sav
    ouroboros  /path/to/saves/ouroboros.sav

The saves are only read (playthrough.py copies them into a temporary user
data folder); keep LIST and the saves out of the repository. A save works
with both releases, so every station is played with the European and the
American ROM from the same save.

The steps hold no game data: area numbers, frame counts and buttons.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

# The most frames a battle may last: the step ends when the field is back
# ("until"), however long its enemies take (an undead that calls a helper,
# a battle that begins later than the one before).
BATTLE_FRAMES = 12000
# A battle: Attack, then the second command (Psynergy) on the next turns,
# the third (Djinn) after it, and A until the battle is won and the field
# is back (frames counted from the battle's first frame).
BATTLE = ([(125, "a"), (275, "a"), (425, "a"), (575, "a"), (725, "a"), (875, "right"), (975, "a"), (1125, "a"),
           (1275, "a"), (1425, "right"), (1525, "right"), (1625, "a"), (1775, "a"), (1925, "a"), (2075, "a"),
           (2225, "a")] + [(f, "a") for f in range(2425, BATTLE_FRAMES, 60)])
# Frames on the field after the battle before the save: the field's music
# and the party come back.
AFTER_BATTLE = 120

# Saving from the field's menu: X, left to the quill (Save), A, the first
# file, A on "overwrite?", left to "yes", A.
SAVE = [(10, "x"), (120, "left"), (200, "a"), (320, "a"), (420, "left"), (460, "a")]


def presses(pairs: list[tuple[int, str]]) -> list[str]:
    return [f"{b}@{f}-{f + 4}" for f, b in pairs]


def zigzag(n: int, first: int = 0, span: int = 90, a: str = "left", b: str = "right") -> list[str]:
    """Walking to and fro n times: span frames one way, then the other."""
    out = []
    for i in range(n):
        s = first + i * 2 * (span + 10)
        out += [f"{a}@{s}-{s + span}", f"{b}@{s + span + 10}-{s + 2 * span + 10}"]
    return out


def dismissing(walk: list[str], frames: int, every: int = 250) -> list[str]:
    """A walk with B pressed every so often: a message on the field (an
    effect that wore off, say) waits for a button, and the party would
    not walk on until it is gone."""
    return walk + [f"b@{f}-{f + 4}" for f in range(every, frames, every)]


def station(area: int, walk: list[str], walk_frames: int, walk_expect=(), battle_walk=None,
            battle_frames: int = BATTLE_FRAMES, wheel: str = "128,100", to_battle_frames: int = 6000,
            test_battle: bool = False) -> dict:
    steps = [
        {"name": "load", "frames": 100, "expect": [
            {"log": "the save is kept in", "anywhere": True},
            {"log": rf"leader's person: .*area {area}\b", "anywhere": True},
            {"log": "the companions: following", "anywhere": True},
            {"log": "Psynergy wheel offers [1-9]", "anywhere": True},
            {"screen": "shown"}]},
        {"name": "heal", "frames": 150, "hold": ["r@10-14"], "expect": [{"log": "quick heal: "}]},
        {"name": "wheel", "frames": 450, "hold": [f"wheel:{wheel}@10-80", "b@330-334"],
         "expect": [{"log": "the Psynergy wheel casts ability"}]},
        # The status (touch screen) and the menu: opened and closed again.
        # A place whose picture moves by itself (clouds) is never quite back.
        {"name": "status", "frames": 300, "hold": ["touch:10,180@20-24", "touch:10,180@170-174"],
         "expect": [{"screen": "moved", "min": 6}, {"screen": "back", "max": 18}]},
        {"name": "menu", "frames": 300, "hold": ["x@10-14", "b@170-174"],
         "expect": [{"screen": "moved", "min": 6}, {"screen": "back", "max": 18}]},
        {"name": "walk", "frames": walk_frames, "hold": walk,
         "expect": [{"screen": "moved", "min": 6}, {"sound": True, "min": 20}] + list(walk_expect)},
    ]
    if battle_walk:
        if battle_walk != "walk":
            # test_battle: the program's test switch (SD_TEST_ENCOUNTER,
            # playthrough.test_env) brings the battle at the first step
            # where the place has battles: the game's own roll of its
            # groups, without waiting for its count.
            to_battle = {"name": "to-battle", "frames": to_battle_frames,
                         "hold": dismissing(battle_walk, to_battle_frames), "expect": []}
            if test_battle:
                to_battle["test_battle"] = True
                to_battle["expect"] = [{"log": "for the test, a battle comes", "anywhere": True}]
            steps.append(to_battle)
        steps.append({"name": "battle", "anchor": "a battle began", "until": "back on the field after the battle",
                      "after": AFTER_BATTLE, "frames": battle_frames, "hold": presses(BATTLE),
                      "expect": [{"log": "a battle began", "anywhere": True},
                                 {"log": "back on the field after the battle"},
                                 {"screen": "moved", "min": 6}, {"sound": True, "min": 20}]})
    steps.append({"name": "save", "frames": 700, "hold": presses(SAVE), "expect": [{"save": "newer"}]})
    return {"area": area, "steps": steps,
            "reload": {"frames": 250, "expect": [{"log": "the save is kept in", "anywhere": True},
                                                 {"log": "the companions: following", "anywhere": True},
                                                 {"screen": "shown"}]}}


# The stations in the game's order. Towns and houses have no enemies: no
# battle there.
STATIONS = {
    # Inside the inventor's shop (Tüftlers Laden), out of its door and back.
    "tueftler": station(23, ["down@0-60"] + zigzag(3, first=150) + ["up@800-900"], 1000),
    # The training place.
    "training": station(28, zigzag(6), 1300),
    # The world map: walking until a battle comes.
    "weltkarte": station(3, zigzag(30), 6000, battle_walk="walk"),
    # The woodcutters' village.
    "holzfaeller": station(36, ["down@0-900"] + zigzag(3, first=950), 1600),
    # An inn's room, out of its door to the next area.
    "gasthaus": station(231, ["down@0-300", "down@400-1100"] + zigzag(2, first=1200), 1700,
                        walk_expect=[{"log": r"leader's person: .*area 230\b"}]),
    # Ouroboros: out to the area next to it, where enemies are.
    "ouroboros": station(148, zigzag(4, a="up", b="down") + ["up@800-900"], 1300,
                         walk_expect=[{"log": r"leader's person: .*area 147\b"}],
                         battle_walk=zigzag(40), to_battle_frames=8000),
    # The alchemy forge, down to the mountain path. Its first part (area
    # 86) has no battles: left along it, down its wooden stairs to the next
    # (area 85, enemies), and to and fro there. A save made with Avoid on
    # meets none while it works (the party is above the place's level):
    # its way runs down as the party walks, and its message is dismissed.
    "alchemieschmiede": station(97, ["down@0-900"], 1300,
                                walk_expect=[{"log": r"leader's person: .*area 86\b"}],
                                battle_walk=["left@0-1350", "down@1400-1950"] + zigzag(28, first=2000),
                                to_battle_frames=8000, test_battle=True),
    # The cloud path: no battle. Where it can be walked from the save, the
    # game rolls none: with the test switch on, Avoid run out and the count
    # past its threshold, 6000 frames of walking there met no battle (the
    # place has no encounter table of its own).
    "wolkenpfad": station(101, zigzag(4, a="up", b="down"), 900),
}

STEP_NAMES = ["load", "heal", "wheel", "status", "menu", "walk", "battle", "save", "reload"]


def write(outdir: str) -> list[str]:
    os.makedirs(outdir, exist_ok=True)
    written = []
    for name, spec in STATIONS.items():
        path = os.path.join(outdir, f"{name}.json")
        with open(path, "w", encoding="utf-8") as f:
            json.dump(spec, f, indent=1)
        written.append(path)
    return written


def read_list(path: str) -> list[tuple[str, str, str]]:
    rows = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            parts = line.split("#", 1)[0].split()
            if not parts:
                continue
            if parts[0] not in STATIONS or len(parts) < 2:
                raise ValueError(f"not a station and a save: {line.strip()}")
            rows.append((parts[0], parts[1], parts[2] if len(parts) > 2 else parts[0]))
    return rows


def table(results: list[tuple[str, str, dict | None]]) -> str:
    """Markdown: a row a station and release, a column a step."""
    out = ["| station | release | run | " + " | ".join(STEP_NAMES) + " |",
           "| --- | --- | --- | " + " | ".join("---" for _ in STEP_NAMES) + " |"]
    for label, rel, report in results:
        if report is None:
            out.append(f"| {label} | {rel} | FAIL (no report) | " + " | ".join("-" for _ in STEP_NAMES) + " |")
            continue
        res = {s["name"]: "PASS" if s["pass"] else "FAIL" for s in report["steps"]}
        run = "PASS" if all(w["pass"] for w in report["run"]) else "FAIL"
        out.append(f"| {label} | {rel} | {run} | " + " | ".join(res.get(s, "n/a") for s in STEP_NAMES) + " |")
    return "\n".join(out)


def outcome(report: dict | None) -> dict[str, bool] | None:
    """Each step's result, the run's too, or None without a report."""
    if report is None:
        return None
    res = {s["name"]: bool(s["pass"]) for s in report["steps"]}
    res["run"] = all(w["pass"] for w in report["run"])
    return res


def differences(results: list[tuple[str, str, dict | None]]) -> list[str]:
    """Stations whose steps came out otherwise in the European release than
    in the American (the golden rule: both the same), one line each."""
    by_label: dict[str, dict[str, dict[str, bool] | None]] = {}
    for label, rel, report in results:
        by_label.setdefault(label, {})[rel] = outcome(report)
    out = []
    for label, rels in by_label.items():
        if "EU" not in rels or "US" not in rels:
            continue
        eu, us = rels["EU"], rels["US"]
        if eu is None or us is None:
            if eu is not us:
                out.append(f"EU != US at {label}: a run without a report")
            continue
        steps = [s for s in ["run"] + STEP_NAMES + sorted(set(eu) | set(us)) if s in eu or s in us]
        odd = sorted({s for s in steps if eu.get(s) != us.get(s)}, key=steps.index)
        if odd:
            out.append(f"EU != US at {label}: " + ", ".join(
                f"{s} {'PASS' if eu.get(s) else 'FAIL' if s in eu else 'n/a'} / "
                f"{'PASS' if us.get(s) else 'FAIL' if s in us else 'n/a'}" for s in odd))
    return out


def run(args) -> int:
    rows = read_list(args.list)
    if args.only:
        rows = [r for r in rows if r[0] in args.only or r[2] in args.only]
    steps_dir = os.path.join(args.out, "steps")
    write(steps_dir)
    roms = [("EU", args.rom_eu), ("US", args.rom_us)]
    results = []
    failed = False
    for name, save, label in rows:
        for rel, rom in roms:
            if not rom:
                continue
            out = os.path.join(args.out, f"{label}-{rel}")
            command = [sys.executable, "-I", os.path.join(HERE, "playthrough.py"), "--binary", args.binary,
                       "--rom", rom, "--save", save, "--steps", os.path.join(steps_dir, f"{name}.json"),
                       "--out", out, "--capture-every", str(args.capture_every)]
            if args.settings:
                command += ["--settings", args.settings]
            if args.user_data:
                command += ["--user-data", args.user_data]
            with open(out + ".txt", "w", encoding="utf-8") as f:
                status = subprocess.run(command, stdout=f, stderr=subprocess.STDOUT, check=False).returncode
            report = None
            if os.path.isfile(os.path.join(out, "report.json")):
                with open(os.path.join(out, "report.json"), encoding="utf-8") as f:
                    report = json.load(f)
            failed |= status != 0
            results.append((label, rel, report))
            print(f"{label} {rel}: {'PASS' if status == 0 else 'FAIL'}", flush=True)
    text = table(results)
    differ = differences(results)
    if args.rom_eu and args.rom_us:
        text += "\n\n" + ("\n".join(differ) if differ else
                            "EU = US: every station's steps came out the same in both releases.")
    failed |= bool(differ)
    with open(os.path.join(args.out, "table.md"), "w", encoding="utf-8") as f:
        f.write(text + "\n")
    print(text)
    return 1 if failed else 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    w = sub.add_parser("write", help="write the steps file of every station")
    w.add_argument("outdir")
    r = sub.add_parser("run", help="play the stations of a list with both ROMs")
    r.add_argument("--list", required=True, help="station and save, one a line (keep it out of the repository)")
    r.add_argument("--binary", required=True)
    r.add_argument("--rom-eu", help="the European ROM (BO5P)")
    r.add_argument("--rom-us", help="the American ROM (BO5E)")
    r.add_argument("--settings")
    r.add_argument("--user-data")
    r.add_argument("--out", default="stations")
    r.add_argument("--capture-every", type=int, default=25)
    r.add_argument("--only", nargs="*", help="only these stations (names or labels)")
    args = parser.parse_args(argv[1:])
    if args.command == "write":
        for p in write(args.outdir):
            print(p)
        return 0
    return run(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
