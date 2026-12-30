#!/usr/bin/env python3
"""Plays a stretch of the game headless from a save and checks each step.

A test run through the game is made of stations: a save somewhere in the
game, and a list of steps to play from it (load, walk, open the Psynergy
wheel, fight a battle, save). This runs the program once without a window
(SDL's offscreen driver, unthrottled) from the save given, pressing the
buttons each step asks for, and then checks every step against the log,
the pictures of the screen and the sound of its frames. With "reload" in
the steps, the save the game wrote is loaded in a second run and checked
too. A table of PASS and FAIL a step is printed, and the output folder gets
report.json, the log, a contact sheet of pictures a step and the sound.

    tools/playthrough/playthrough.py --binary build/silver-dawn \\
        --rom path/to/BO5P.nds --save path/to/BO5P.sav \\
        --steps tools/playthrough/example_steps.json --out run-1

The steps file (JSON) holds no game data: only frame counts, buttons and
what to expect. See example_steps.json and README.md beside this file.
The ROM and the save are given as arguments and never copied anywhere but a
temporary user data folder, which is removed afterwards.

The game libraries are taken from the user data folder given (by default
the program's own, ~/.local/share/silver-dawn), as tools/release_smoke.py
does: game/ for the European release, game/9bcb2552/ for the American.
Without them the game is interpreted (slower).

Exit status: 0 when every step passed, 1 when one failed, 2 for wrong
arguments.
"""

from __future__ import annotations

import argparse
import array
import bisect
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

# The title's presses that take the game from its opening into the save's
# first file, as tests do (docs/DEVELOPMENT.md): the field is shown from
# about frame 1300.
BOOT = ["start@520-524", "a@620-624", "a@720-724", "a@820-824", "a@950-954", "a@1050-1054", "a@1150-1154",
        "a@1250-1254"]
FIRST_FRAME = 1300
# The frames a step that waits for a line of the log ("until") lasts when
# it never began (its anchor was not found).
MISSED_STEP_FRAMES = 60

# The save's file name the program looks for, by the ROM's game code; the
# American release has its own code and so its own name (app/build_tools.h).
SAVE_NAMES = {"BO5P": ["BO5P.sav"], "BO5E": ["BO5E-9bcb2552.sav", "BO5E.sav"]}
LIBRARY_DIRS = {"BO5P": "", "BO5E": "9bcb2552"}
# The game library's file names: silver-dawn-game from v0.1.0-pre.470 on,
# bright-dawn-game before (the program renames an old one at its start).
LIBRARY_NAMES = ("silver-dawn-game", "bright-dawn-game")
# Settings every run has (ui/game_settings.h): a window, not full screen,
# and the recommended settings taken as applied (the highest version).
FIXED = {"display.fullscreen": "off", "program.recommended": "1000"}

# The program's sound recording: 48,000 samples a second, the game's frames
# at the console's rate.
SOUND_RATE = 48000
CONSOLE_FPS = 59.8261

# Lines of the log that are always a fault, whatever the step.
FAULTS = [
    (r"has not finished a frame", "the game stopped finishing frames"),
    (r"went on after .* without a frame", "the game was stuck for a while"),
    (r"\bERROR\b", "an error"),
]

LOG_LINE = re.compile(r"^\S+ \S+\s+([0-9.]+) (\w+)\s+(\w+)\s+(.*)$")
FRAME_MARK = re.compile(r"frame (\d+):")


# The save --------------------------------------------------------------------

def save_summary(data: bytes) -> dict | None:
    """The newest of the game's save blocks (ui/save_summary.h): how often
    it was saved, the time played (frames), the leader's level."""
    best = None
    for off in range(0, len(data) - 0x4000 + 1, 0x4000):
        if data[off:off + 8] != b"TLMCDDSG":
            continue
        count, = struct.unpack_from("<I", data, off + 0x14)
        frames, = struct.unpack_from("<I", data, off + 0x38)
        level, = struct.unpack_from("<H", data, off + 0x70)
        if best is None or count > best["count"]:
            best = {"count": count, "frames": frames, "level": level}
    return best


def play_time(frames: int) -> str:
    seconds = frames // 60
    return f"{seconds // 3600}:{seconds // 60 % 60:02}"


# The steps -------------------------------------------------------------------

def parse_hold(text: str, start: int, last: int | None = None) -> list[str]:
    """One press of a step, its frames counted from the step's start, as
    the program's options: BUTTON@F-L, touch:X,Y@F-L, wheel:X,Y@F-L (the
    Psynergy wheel held open, the pointer at X,Y), stick:X,Y@F-L. A press
    past `last` (the step's end) is left out or cut there."""
    kind, _, rest = text.rpartition(":") if ":" in text else ("", "", text)
    what, _, frames = rest.partition("@")
    first, _, end = frames.partition("-")
    a = start + int(first)
    b = start + int(end) if end else a + 4
    option = {"": "--hold", "touch": "--touch", "wheel": "--psynergy-wheel", "stick": "--stick"}.get(kind)
    if option is None:
        raise ValueError(f"not understood: {text}")
    if last is not None:
        if a > last:
            return []
        b = min(b, last)
    return [option, f"{what}@{a}-{b}"]


def plan(steps: list[dict], first: int = FIRST_FRAME, anchors: dict[int, int] | None = None,
         ends: dict[int, int] | None = None) -> list[dict]:
    """The steps with their first and last frame. A step with "anchor" (a
    pattern of the log) begins where that line was found (anchors: step's
    index -> frame); the step before it ends there. A step with "until" (a
    pattern of the log) ends where that line was found, "after" frames
    later (ends: step's index -> its last frame), at the latest after its
    "frames"; the next step begins after it."""
    anchors, ends = anchors or {}, ends or {}
    out = []
    at = first
    for i, s in enumerate(steps):
        if i in anchors and out and anchors[i] > out[-1]["first"]:
            out[-1]["last"] = anchors[i] - 1
            at = anchors[i]
        last = at + int(s["frames"]) - 1
        if i in ends and at <= ends[i] < last:
            last = ends[i]
        out.append(dict(s, first=at, last=last))
        at = last + 1
    return out


def holds(steps: list[dict]) -> list[str]:
    options = []
    for s in steps:
        for h in s.get("hold", []):
            options += parse_hold(h, s["first"], s["last"])
    return options


def test_env(steps: list[dict]) -> dict[str, str]:
    """The program's test switches the steps ask for: "test_battle": true
    on a step brings a battle at the first step where the place has battles
    from that step's first frame on (SD_TEST_ENCOUNTER), once."""
    for s in steps:
        if s.get("test_battle"):
            return {"SD_TEST_ENCOUNTER": str(s["first"])}
    return {}


# The log ---------------------------------------------------------------------

class Log:
    """The program's log, each line with the frame it was written in (from
    the "frame N:" lines the debug level writes each second)."""

    def __init__(self, text: str):
        self.lines: list[tuple[float, str, str]] = []  # (seconds, level, text)
        marks: list[tuple[float, int]] = [(0.0, 0)]
        for raw in text.splitlines():
            m = LOG_LINE.match(raw)
            if not m:
                continue
            t, level, cat, msg = float(m.group(1)), m.group(2), m.group(3), m.group(4)
            self.lines.append((t, level, f"{level} {cat} {msg}"))
            f = FRAME_MARK.match(msg)
            if cat == "game" and f:
                marks.append((t, int(f.group(1))))
        marks.sort()
        self.times = [m[0] for m in marks]
        self.frames = [m[1] for m in marks]

    def frame_at(self, t: float) -> int:
        i = bisect.bisect_right(self.times, t) - 1
        if i < 0:
            return 0
        if i + 1 >= len(self.times):
            return self.frames[i]
        t0, t1, f0, f1 = self.times[i], self.times[i + 1], self.frames[i], self.frames[i + 1]
        return f0 + int((f1 - f0) * (t - t0) / (t1 - t0)) if t1 > t0 else f0

    def between(self, first: int, last: int) -> list[tuple[int, str]]:
        return [(f, s) for f, s in ((self.frame_at(t), s) for t, _, s in self.lines) if first <= f <= last]

    def all(self) -> list[tuple[int, str]]:
        return [(self.frame_at(t), s) for t, _, s in self.lines]


# Pictures and sound ----------------------------------------------------------

def grey(path: str):
    try:
        from PIL import Image  # noqa: PLC0415
    except ImportError:
        return None
    if not path or not os.path.isfile(path):
        return None
    return Image.open(path).convert("L").resize((64, 96))


def difference(a, b) -> float:
    if a is None or b is None:
        return -1.0
    pa, pb = a.tobytes(), b.tobytes()
    return sum(abs(x - y) for x, y in zip(pa, pb)) / len(pa)


def spread(image, half: int) -> float:
    """How much a screen's picture varies (0: one colour): half 0 the top
    screen, 1 the bottom."""
    if image is None:
        return -1.0
    w, h = image.size
    px = image.crop((0, half * h // 2, w, (half + 1) * h // 2)).tobytes()
    mean = sum(px) / len(px)
    return (sum((p - mean) ** 2 for p in px) / len(px)) ** 0.5


class Sound:
    def __init__(self, path: str):
        self.samples = array.array("h")
        if os.path.isfile(path):
            with wave.open(path) as w:
                self.channels = w.getnchannels()
                self.samples = array.array("h", w.readframes(w.getnframes()))
        else:
            self.channels = 2

    def loudness(self, first: int, last: int) -> float:
        a = int(first / CONSOLE_FPS * SOUND_RATE) * self.channels
        b = int((last + 1) / CONSOLE_FPS * SOUND_RATE) * self.channels
        part = self.samples[a:b:7]
        return sum(abs(s) for s in part) / len(part) if part else 0.0


# Running ---------------------------------------------------------------------

def game_code(rom: str) -> str:
    with open(rom, "rb") as f:
        f.seek(0x0C)
        return f.read(4).decode("ascii", "replace")


def run_program(args, code: str, save: str, frames: int, extra: list[str], out: str,
                env_extra: dict[str, str] | None = None) -> dict:
    """Runs the program from `save`; returns its log, exit status and the
    save it kept afterwards (bytes). `env_extra`: the program's test
    switches (test_env)."""
    home = tempfile.mkdtemp(prefix="sd-playthrough-")
    data = os.path.join(home, "silver-dawn")
    os.makedirs(os.path.join(data, "saves"))
    library = LIBRARY_DIRS.get(code, "")
    target = os.path.join(data, "game", library)
    os.makedirs(target, exist_ok=True)
    if args.user_data:
        source = os.path.join(args.user_data, "game", library)
        if os.path.isdir(source):
            for name in os.listdir(source):
                if name.startswith(LIBRARY_NAMES):
                    os.symlink(os.path.realpath(os.path.join(source, name)), os.path.join(target, name))
    for name in SAVE_NAMES.get(code, ["BO5P.sav"]):
        with open(save, "rb") as f, open(os.path.join(data, "saves", name), "wb") as g:
            g.write(f.read())
    # The settings given, and a window of the size asked for: the program
    # starts full screen unless its settings say otherwise (it has no
    # --windowed any more), and the pictures and the Psynergy wheel's
    # pointer are counted in a 256 by 384 window. The recommended settings
    # are marked as applied, else a first start changes the settings given
    # (full screen and the side column, once for everybody).
    settings = ""
    if args.settings:
        with open(args.settings, encoding="utf-8") as f:
            settings = f.read()
    settings = "".join(l for l in settings.splitlines(keepends=True) if not l.startswith(tuple(FIXED)))
    if settings and not settings.endswith("\n"):
        settings += "\n"
    with open(os.path.join(data, "settings.txt"), "w", encoding="utf-8") as f:
        f.write(settings + "".join(f"{k} = {v}\n" for k, v in FIXED.items()))
    command = [args.binary, "--unthrottled", "--threads", "off", "--log-level", "debug", "--frames", str(frames),
               "--window-size", "256x384", "--capture", out + ".bmp"]
    for hold in BOOT:
        command += ["--hold", hold]
    command += extra + [args.rom]
    env = dict(os.environ, XDG_DATA_HOME=home, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
               **(env_extra or {}))
    status, hung = None, False
    with open(out + ".out", "w") as stdout:
        try:
            status = subprocess.run(command, env=env, stdout=stdout, stderr=subprocess.STDOUT,
                                    timeout=args.timeout, check=False).returncode
        except subprocess.TimeoutExpired:
            hung = True
    text, not_native = "", ""
    logs = os.path.join(data, "logs")
    if os.path.isdir(logs):
        for name in sorted(os.listdir(logs)):
            with open(os.path.join(logs, name), encoding="utf-8", errors="replace") as f:
                if name.startswith("silver-dawn-"):
                    text += f.read()
                elif name.startswith("not-native-"):
                    not_native += f.read()
    with open(out + ".log", "w", encoding="utf-8") as f:
        f.write(text)
    # Where the game's code ran in the interpreter: for
    # tools/gamebuilder/harvest_entries.py.
    if not_native:
        with open(out + ".not-native.log", "w", encoding="utf-8") as f:
            f.write(not_native)
    kept = None
    m = re.search(r"the save is kept in (.*)$", text, re.M)
    if m and os.path.isfile(m.group(1).strip()):
        with open(m.group(1).strip(), "rb") as f:
            kept = f.read()
    shutil.rmtree(home, ignore_errors=True)
    return {"log": text, "status": status, "hung": hung, "save": kept, "not_native": not_native}


def pictures(out: str, every: int, first: int, last: int) -> dict[int, str]:
    """The pictures written for frames first..last, as PNG (the BMPs are
    removed): frame -> path."""
    found = {}
    try:
        from PIL import Image  # noqa: PLC0415
    except ImportError:
        Image = None
    for f in range(first, last + 1, every):
        bmp = f"{out}-{f}.bmp"
        if os.path.isfile(bmp):
            png = bmp[:-4] + ".png"
            if Image is not None:
                Image.open(bmp).save(png)
                os.remove(bmp)
                found[f] = png
            else:
                found[f] = bmp
    if os.path.isfile(out + ".bmp") and Image is not None:
        Image.open(out + ".bmp").save(out + ".png")
        os.remove(out + ".bmp")
    return found


def nearest(shots: dict[int, str], frame: int) -> str | None:
    before = [f for f in shots if f <= frame]
    return shots[max(before)] if before else None


def sheet(paths: list[str], target: str) -> None:
    try:
        from PIL import Image  # noqa: PLC0415
    except ImportError:
        return
    paths = [p for p in paths if p]
    if not paths:
        return
    if len(paths) > 12:
        paths = [paths[i * (len(paths) - 1) // 11] for i in range(12)]
    w, h = 128, 192
    out = Image.new("RGB", (w * len(paths), h))
    for i, p in enumerate(paths):
        out.paste(Image.open(p).convert("RGB").resize((w, h)), (i * w, 0))
    out.save(target)


# Checking ---------------------------------------------------------------------

def check_step(step: dict, log: Log, shots: dict[int, str], sound: Sound, saves: dict) -> list[tuple[bool, str]]:
    results = []
    lines = log.between(step["first"], step["last"] + step.get("slack", 60))
    for e in step.get("expect", []):
        if "log" in e:
            pool = log.all() if e.get("anywhere") else lines
            hit = next((s for _, s in pool if re.search(e["log"], s)), None)
            results.append((hit is not None, f"log /{e['log']}/: " + (hit[:90] if hit else "not found")))
        elif "no_log" in e:
            hit = next((s for _, s in lines if re.search(e["no_log"], s)), None)
            results.append((hit is None, f"no /{e['no_log']}/" + (f": {hit[:90]}" if hit else "")))
        elif e.get("screen") == "shown":
            g = grey(nearest(shots, step["last"]))
            top, bottom = spread(g, 0), spread(g, 1)
            least = e.get("min", 8)
            results.append((top > least and bottom > least, f"screens shown (spread {top:.0f} / {bottom:.0f})"))
        elif e.get("screen") == "changed":
            frame = step["first"] + int(e.get("from", 0))
            a, b = grey(nearest(shots, frame)), grey(nearest(shots, step["last"]))
            d = difference(a, b)
            results.append((d >= e.get("min", 6), f"screen changed {d:.1f} (at least {e.get('min', 6)})"))
        elif e.get("screen") == "back":
            # The picture at the step's end is near the one at frame `at`
            # of the step (a menu closed again, say).
            frame = step["first"] + int(e.get("at", 0))
            a, b = grey(nearest(shots, frame)), grey(nearest(shots, step["last"]))
            d = difference(a, b)
            results.append((0 <= d <= e.get("max", 12), f"screen back {d:.1f} (at most {e.get('max', 12)})"))
        elif e.get("screen") == "moved":
            # Some picture within the step differs from its first: something moved.
            frames = sorted(f for f in shots if step["first"] <= f <= step["last"])
            g0 = grey(shots[frames[0]]) if frames else None
            d = max((difference(g0, grey(shots[f])) for f in frames[1:]), default=-1.0)
            results.append((d >= e.get("min", 6), f"screen moved {d:.1f} (at least {e.get('min', 6)})"))
        elif "sound" in e:
            level = sound.loudness(step["first"], step["last"])
            results.append((level >= e.get("min", 30), f"sound level {level:.0f} (at least {e.get('min', 30)})"))
        elif e.get("save") == "newer":
            before, after = saves.get("before"), saves.get("after")
            ok = bool(before and after and after["count"] > before["count"])
            results.append((ok, "saved: " + (f"save {before['count']} -> {after['count']}, "
                                             f"{play_time(after['frames'])} played" if before and after else
                                             "no save kept")))
        else:
            results.append((False, f"expectation not understood: {e}"))
    return results


def faults(log: Log, first: int, last: int) -> list[str]:
    out = []
    for f, s in log.between(first, last):
        for pattern, what in FAULTS:
            if re.search(pattern, s):
                out.append(f"frame {f}: {what}: {s[:120]}")
    return out


def warnings(log: Log) -> list[str]:
    return [f"frame {f}: {s[:140]}" for f, s in log.all() if s.startswith("WARN")]


def interpreted(not_native: str, text: str, top: int = 5) -> dict:
    total = re.search(r"(\d+) instructions interpreted, (\d+) places interpreted", text)
    rows = [l.split("\t") for l in not_native.splitlines() if l.startswith("0x")]
    return {"instructions": int(total.group(1)) if total else -1, "places": int(total.group(2)) if total else -1,
            "top": [f"{r[0]} {r[1]} entered {r[2]}x, {r[3]} instructions ({r[6] if len(r) > 6 else ''})"
                    for r in rows[:top]]}


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--binary", required=True, help="the program (silver-dawn)")
    parser.add_argument("--rom", required=True, help="the ROM (BO5P or BO5E)")
    parser.add_argument("--save", required=True, help="the save to start from (not changed)")
    parser.add_argument("--steps", required=True, help="the steps (JSON)")
    parser.add_argument("--settings", help="a settings.txt to use (else the defaults)")
    parser.add_argument("--user-data", default=os.path.expanduser("~/.local/share/silver-dawn"),
                        help="the user data folder whose game/ holds the game libraries")
    parser.add_argument("--out", default="playthrough", help="the folder for pictures, logs and sound")
    parser.add_argument("--capture-every", type=int, default=20, help="a picture each N frames")
    parser.add_argument("--timeout", type=int, default=3600, help="seconds before a run counts as hung")
    args = parser.parse_args(argv[1:])
    code = game_code(args.rom)
    if code not in SAVE_NAMES:
        print(f"not a ROM of Dark Dawn's European or American release: {code}")
        return 2
    with open(args.steps, encoding="utf-8") as f:
        spec = json.load(f)
    first = spec.get("first_frame", FIRST_FRAME)
    os.makedirs(args.out, exist_ok=True)
    out = os.path.join(args.out, "run")
    # Steps that begin at a line of the log (a battle, say), and steps that
    # end at one (the battle's end): found by a run up to the step before,
    # or up to the step's latest end, as the game plays the same each time
    # from the same save and presses.
    anchors: dict[int, int] = {}
    ends: dict[int, int] = {}
    missed: set[int] = set()
    unended: set[int] = set()

    # The steps before an anchor do not move: the test switches' frames are
    # known before the probes (and the same in each run).
    switches = test_env(plan(spec["steps"], first))

    def probe_for(pattern: str, upto: int, name: str) -> int | None:
        """The first frame of the last step of the first `upto` steps at
        or after which the log has a line of `pattern`, or None."""
        probe_steps = plan(spec["steps"][:upto], first, anchors, ends)
        probe = os.path.join(args.out, name)
        found = run_program(args, code, args.save, probe_steps[-1]["last"] + 1, holds(probe_steps), probe, switches)
        for suffix in (".bmp", ".out"):
            if os.path.isfile(probe + suffix):
                os.remove(probe + suffix)
        return next((f for f, line in Log(found["log"]).all()
                     if f >= probe_steps[-1]["first"] and re.search(pattern, line)), None)

    for i, s in enumerate(spec["steps"]):
        if "anchor" in s and i > 0:
            hit = probe_for(s["anchor"], i, f"probe-{i}")
            if hit is None:
                missed.add(i)
            else:
                anchors[i] = hit
        if "until" in s and i in missed:
            # It never began (no battle came): nothing to wait for, and
            # its presses would only go to the field.
            unended.add(i)
            ends[i] = plan(spec["steps"][:i + 1], first, anchors, ends)[-1]["first"] + MISSED_STEP_FRAMES - 1
        elif "until" in s:
            hit = probe_for(s["until"], i + 1, f"probe-{i}-end")
            if hit is None:
                unended.add(i)
            else:
                ends[i] = hit + int(s.get("after", 0))
    steps = plan(spec["steps"], first, anchors, ends)
    last = steps[-1]["last"] if steps else first
    extra = ["--capture-every", str(args.capture_every), "--capture-from", str(FIRST_FRAME - 100),
             "--record-sound", out + ".wav"] + holds(steps)
    with open(args.save, "rb") as f:
        before = save_summary(f.read())
    print(f"{code}: {len(steps)} steps, frames {FIRST_FRAME}-{last}; the save: "
          + (f"saved {before['count']} times, {play_time(before['frames'])} played, level {before['level']}"
             if before else "none found"))
    ran = run_program(args, code, args.save, last + 1, extra, out, switches)
    log = Log(ran["log"])
    shots = pictures(out, args.capture_every, FIRST_FRAME - 100, last + 1)
    sound = Sound(out + ".wav")
    after = save_summary(ran["save"]) if ran["save"] else None
    saves = {"before": before, "after": after}
    report = {"rom": code, "steps": []}
    failed = False
    whole = [(not ran["hung"], "hung: no end within the timeout" if ran["hung"] else "ended"),
             (ran["status"] == 0, f"exit status {ran['status']}"),
             ("the frames asked for were run" in ran["log"], "all frames run")]
    for s in steps:
        results = check_step(s, log, shots, sound, saves)
        i = steps.index(s)
        if "until" in s:
            results.insert(0, (i not in unended, f"ended at frame {s['last']}, after /{s['until']}/"
                               if i not in unended else f"/{s['until']}/ not found within {s['frames']} frames"))
        if "anchor" in s:
            results.insert(0, (i not in missed, f"began at frame {s['first']}" if i not in missed else
                               f"/{s['anchor']}/ not found in the step before"))
        results += [(False, f) for f in faults(log, s["first"], s["last"])]
        ok = all(r[0] for r in results)
        failed |= not ok
        name = s["name"]
        sheet([shots[f] for f in sorted(shots) if s["first"] <= f <= s["last"]],
              os.path.join(args.out, f"step-{name}.png"))
        report["steps"].append({"name": name, "frames": [s["first"], s["last"]], "pass": ok,
                                "checks": [{"pass": r[0], "what": r[1]} for r in results]})
    reload = spec.get("reload")
    if reload:
        rout = os.path.join(args.out, "reload")
        rsteps = plan([dict(reload, name="reload")])
        if ran["save"] is None:
            results = [(False, "no save to reload")]
        else:
            kept = os.path.join(args.out, "kept.sav")
            with open(kept, "wb") as f:
                f.write(ran["save"])
            rextra = ["--capture-every", str(args.capture_every), "--capture-from", str(FIRST_FRAME - 100),
                      "--record-sound", rout + ".wav"]
            rextra += holds(rsteps)
            rran = run_program(args, code, kept, rsteps[0]["last"] + 1, rextra, rout)
            os.remove(kept)  # A save: not left in the output folder.
            rlog = Log(rran["log"])
            rshots = pictures(rout, args.capture_every, FIRST_FRAME - 100, rsteps[0]["last"] + 1)
            results = [(rran["status"] == 0 and not rran["hung"], f"exit status {rran['status']}")]
            results += check_step(rsteps[0], rlog, rshots, Sound(rout + ".wav"), {})
            results += [(False, f) for f in faults(rlog, 0, rsteps[0]["last"])]
            sheet([rshots[f] for f in sorted(rshots)], os.path.join(args.out, "step-reload.png"))
            report["reload_warnings"] = warnings(rlog)
        ok = all(r[0] for r in results)
        failed |= not ok
        report["steps"].append({"name": "reload", "pass": ok,
                                "checks": [{"pass": r[0], "what": r[1]} for r in results]})
    failed |= not all(w[0] for w in whole)
    report["run"] = [{"pass": w[0], "what": w[1]} for w in whole]
    report["warnings"] = warnings(log)
    report["faults"] = faults(log, 0, last + 10_000)
    report["interpreted"] = interpreted(ran["not_native"], ran["log"])
    report["save_after"] = after
    with open(os.path.join(args.out, "report.json"), "w", encoding="utf-8") as f:
        json.dump(report, f, indent=1)
    print(f"{'step':12} result  details")
    print(f"{'run':12} {'PASS' if all(w[0] for w in whole) else 'FAIL':6}  " + "; ".join(w[1] for w in whole))
    for s in report["steps"]:
        print(f"{s['name']:12} {'PASS' if s['pass'] else 'FAIL':6}  "
              + "; ".join(("" if c["pass"] else "FAIL ") + c["what"] for c in s["checks"]))
    for w in report["warnings"]:
        print("warning: " + w)
    i = report["interpreted"]
    print(f"interpreted: {i['instructions']} instructions in {i['places']} places")
    for t in i["top"]:
        print("  " + t)
    print("FAILED" if failed else "All steps passed.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
