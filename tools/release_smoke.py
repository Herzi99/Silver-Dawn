#!/usr/bin/env python3
"""Plays both releases of the game headless and checks Silver Dawn's features.

Run before every release (docs/DEVELOPMENT.md, "Both releases"), through
tools/check_both_releases.sh. For the European ROM (BO5P) and the American
one (BO5E) given, each from the same save, the program is run without a
window (SDL's offscreen driver, unthrottled) and the log, the pictures and
the sound are checked:

  title       the title is shown (3D on both screens, its logo)
  save        the save is loaded
  field       the field is reached and the companions follow the leader
  heal        R heals the party (quick heal: a member must be hurt in the save
              and one must know a healing Psynergy)
  wheel       the Psynergy wheel offers Psynergy
  menu        X opens the game's menu, B closes it again (pictures)
  texts       the R shortcut's texts are changed in the message files
  sound       the sound is not silent
  battle      with --battle-save: walking up from that save begins a battle

A table of PASS and FAIL is printed; the pictures, logs and sound are left
in the output folder. Exit status 1 if any check failed in either release.

The game libraries are taken from the user data folder given (by default
the program's own, ~/.local/share/silver-dawn): its game/ folder, which has
the European release's game library and, in game/9bcb2552/, the
American's, as the launcher builds them. Without them the game is
interpreted (slower) and the party cannot follow.

Nothing of the ROMs is kept: the output folder holds only what the program
wrote (pictures of the screen and the log); do not commit it.
"""

from __future__ import annotations

import argparse
import array
import os
import shutil
import subprocess
import sys
import tempfile
import wave

# The frames of the run from the save: the boot presses take the game from
# its title into the save (as tests do), the field is shown from about 1100.
BOOT = ["start@520-524", "a@620-624", "a@720-724", "a@820-824", "a@950-954", "a@1050-1054"]
FRAMES = 2100
HEAL_FRAME = 1400
MENU_BEFORE, MENU_OPEN, MENU_CLOSE = 1600, 1650, 1850
MENU_SHOWN, MENU_GONE = 1800, 2000
BATTLE_FRAMES = 1700

SAVE_NAMES = {"BO5P": "BO5P.sav", "BO5E": "BO5E-9bcb2552.sav"}
LIBRARY_DIRS = {"BO5P": "", "BO5E": "9bcb2552"}


def game_code(rom: str) -> str:
    with open(rom, "rb") as f:
        f.seek(0x0C)
        return f.read(4).decode("ascii", "replace")


def run(binary: str, rom: str, save: str, user_data: str | None, out: str, frames: int, extra: list[str],
        settings: str | None) -> str:
    """Runs the program on `rom` from `save`; returns the log's text."""
    code = game_code(rom)
    home = tempfile.mkdtemp(prefix="sd-smoke-")
    data = os.path.join(home, "silver-dawn")
    os.makedirs(os.path.join(data, "saves"))
    os.makedirs(os.path.join(data, "game"))
    if user_data:
        source = os.path.join(user_data, "game", LIBRARY_DIRS.get(code, ""))
        target = os.path.join(data, "game", LIBRARY_DIRS.get(code, ""))
        os.makedirs(target, exist_ok=True)
        if os.path.isdir(source):
            for name in os.listdir(source):
                # The library by its name of now, or of before (which the
                # program renames at its start).
                if name.startswith(("silver-dawn-game", "bright-dawn-game")):
                    shown = "silver-dawn-game" + name[len("silver-dawn-game"):] if name.startswith("silver") \
                        else "silver-dawn-game" + name[len("bright-dawn-game"):]
                    if not os.path.lexists(os.path.join(target, shown)):
                        os.symlink(os.path.join(source, name), os.path.join(target, shown))
    shutil.copy(save, os.path.join(data, "saves", SAVE_NAMES.get(code, "BO5P.sav")))
    if settings:
        shutil.copy(settings, os.path.join(data, "settings.txt"))
    args = [binary, "--unthrottled", "--threads", "off", "--frames", str(frames), "--capture", out + ".bmp"]
    for hold in BOOT:
        args += ["--hold", hold]
    args += extra + [rom]
    env = dict(os.environ, XDG_DATA_HOME=home, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy")
    with open(out + ".out", "w") as stdout:
        subprocess.run(args, env=env, stdout=stdout, stderr=subprocess.STDOUT, timeout=3600, check=False)
    text = ""
    logs = os.path.join(data, "logs")
    if os.path.isdir(logs):
        for name in sorted(os.listdir(logs)):
            if name.startswith("silver-dawn-"):
                with open(os.path.join(logs, name), encoding="utf-8", errors="replace") as f:
                    text += f.read()
    with open(out + ".log", "w", encoding="utf-8") as f:
        f.write(text)
    shutil.rmtree(home, ignore_errors=True)
    return text


def picture(path: str):
    try:
        from PIL import Image  # noqa: PLC0415
    except ImportError:
        return None
    if not os.path.isfile(path):
        return None
    image = Image.open(path).convert("L").resize((128, 96))
    png = path[:-4] + ".png"
    Image.open(path).save(png)
    os.remove(path)
    return list(image.tobytes())  # One byte a pixel (grey).


def difference(a, b) -> float:
    if a is None or b is None:
        return -1.0
    return sum(abs(x - y) for x, y in zip(a, b)) / len(a)


def loudness(path: str) -> float:
    if not os.path.isfile(path):
        return 0.0
    with wave.open(path) as w:
        samples = array.array("h", w.readframes(w.getnframes()))
    if not samples:
        return 0.0
    step = samples[::7]
    return sum(abs(s) for s in step) / len(step)


def check_release(name: str, rom: str, args) -> dict[str, tuple[bool, str]]:
    out = os.path.join(args.out, name)
    extra = ["--hold", f"r@{HEAL_FRAME}-{HEAL_FRAME + 4}", "--hold", f"x@{MENU_OPEN}-{MENU_OPEN + 4}",
             "--hold", f"b@{MENU_CLOSE}-{MENU_CLOSE + 4}", "--capture-every", "50", "--capture-from",
             str(MENU_BEFORE), "--record-sound", out + ".wav"]
    log = run(args.binary, rom, args.save, args.user_data, out, FRAMES, extra, args.settings)
    results: dict[str, tuple[bool, str]] = {}

    def has(text: str) -> bool:
        return text in log

    def line(text: str) -> str:
        for l in log.splitlines():
            if text in l:
                return l.split("  ")[-1].strip()[:70]
        return "not in the log"

    results["title"] = (has("the title is shown"), line("the title is shown"))
    results["save"] = (has("the save is kept in"), "loaded" if has("the save is kept in") else "no save")
    results["field"] = (has("the companions: following"), line("companion "))
    results["heal"] = (has("quick heal:"), line("quick heal:"))
    wheel = [l for l in log.splitlines() if "the Psynergy wheel offers" in l]
    offers = wheel[-1].split("offers ")[1] if wheel else ""
    results["wheel"] = (bool(offers) and not offers.startswith("0 "), offers or "not in the log")
    results["texts"] = (has("texts of the R shortcut changed"), line("texts of the R shortcut changed"))
    shots = {f: picture(f"{out}-{f}.bmp") for f in range(MENU_BEFORE, FRAMES, 50)}
    picture(out + ".bmp")
    opened = difference(shots.get(MENU_BEFORE), shots.get(MENU_SHOWN))
    closed = difference(shots.get(MENU_BEFORE), shots.get(MENU_GONE))
    results["menu"] = (opened > 8 and 0 <= closed < opened / 2, f"opened {opened:.1f}, closed {closed:.1f}")
    level = loudness(out + ".wav")
    results["sound"] = (level > 50, f"mean level {level:.0f}")
    if args.battle_save:
        bout = os.path.join(args.out, name + "-battle")
        blog = run(args.binary, rom, args.battle_save, args.user_data, bout, BATTLE_FRAMES,
                   ["--hold", f"up@1150-{BATTLE_FRAMES}", "--capture-every", "100", "--capture-from", "1100"],
                   args.settings)
        for f in range(1100, BATTLE_FRAMES, 100):
            picture(f"{bout}-{f}.bmp")
        picture(bout + ".bmp")
        results["battle"] = ("a battle began" in blog, "began" if "a battle began" in blog else "no battle")
    return results


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--binary", required=True, help="the program (silver-dawn)")
    parser.add_argument("--eu", required=True, help="the European ROM (BO5P)")
    parser.add_argument("--us", required=True, help="the American ROM (BO5E)")
    parser.add_argument("--save", required=True, help="a save on the field (Patcher's Place), a member hurt")
    parser.add_argument("--battle-save", help="a save on the world map where walking up meets enemies")
    parser.add_argument("--settings", help="a settings.txt to use (else the defaults)")
    parser.add_argument("--user-data", default=os.path.expanduser("~/.local/share/silver-dawn"),
                        help="the user data folder whose game/ holds the game libraries")
    parser.add_argument("--out", default="release-check", help="the folder for pictures, logs and sound")
    args = parser.parse_args(argv[1:])
    os.makedirs(args.out, exist_ok=True)
    found = {"BO5P": game_code(args.eu), "BO5E": game_code(args.us)}
    for want, got in found.items():
        if got != want:
            print(f"the ROM given for {want} is {got}")
            return 2
    table = {name: check_release(name, rom, args) for name, rom in (("EU", args.eu), ("US", args.us))}
    checks = list(table["EU"].keys())
    failed = False
    print(f"{'check':8} {'EU':6} {'US':6}  EU / US")
    for c in checks:
        eu, us = table["EU"][c], table["US"][c]
        failed |= not eu[0] or not us[0]
        print(f"{c:8} {'PASS' if eu[0] else 'FAIL':6} {'PASS' if us[0] else 'FAIL':6}  {eu[1]} / {us[1]}")
    print("FAILED: a release may not be made" if failed else "Both releases pass.")
    print(f"Pictures, logs and sound in {args.out}/ (not for the repository).")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
