#!/usr/bin/env python3
"""Checks that the translator translates the same code of both releases.

usage: compare_releases.py --eu-code DIR --us-code DIR [--jobs N] [--most N]
       compare_releases.py --binary PATH --eu BO5P.nds --us BO5E.nds [--jobs N]

--eu-code and --us-code are the program code of the European (BO5P) and the
American release (BO5E), as `silver-dawn --extract-code ROM DIR` writes it;
with --binary (Silver Dawn) and the ROMs, the code is extracted into a temporary folder
(removed afterwards) first.

The translator finds the functions of each release as it does when it
builds a game library (tools/translator/translate_game.py, with the known
entries of tools/translator/known_entries.txt), and each function of one
release is looked for in the other's code (release_match.py): the same code,
a little lower or higher. The check fails where a function of one release is
translated and the same code in the other is not, so that one release would
leave it to the interpreter: a known entry of one release only, say.

The places inside functions where translated code is entered too (where a
thread can be resumed) are compared the same way, of the functions
translated in both.

Exit status 1 when the releases differ by more than a few functions
(--allowed) or places (--allowed-places), with the first differences
(--most, default 40) listed. The known entries are checked too: each line's
places must be the same code in both releases. Part of the check before a release
(tools/check_both_releases.sh); it needs both ROMs, so it does not run in CI.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import release_match  # noqa: E402
from release_match import translate_game  # noqa: E402
from dslab import arm_analysis  # noqa: E402


# The differences each release may have. Bytes the analysis reads as code
# though they are not (data, or the middle of another overlay's code that a
# known entry was given to with the rest of the overlays at its address) can
# hold a call that goes elsewhere in each release, and so start a function
# in one of them only. That is a few dozen of about 21,000 functions; a
# known entry of one release alone, or one at another place in the other,
# makes hundreds (3,241 functions of the European release were not
# translated in the American before the entries were given to both).
ALLOWED = 40
# The places inside functions where translated code is entered too (about
# 30,000 of them) each release may have that the other has not: as many
# for each as functions. They lie in the overlays that share memory
# (overlay 344 to 363), whose code each release holds at other places.
PLACES_ALLOWED = 60
# How far from the place matched a function of the other release may start.
NEAR = 8


def check_entries(eu, us) -> list:
    """Lines of known_entries.txt whose places are not the same code in both
    releases: [(line number, text, why)]."""
    out = []
    to_us, to_eu = release_match.Matcher(eu, us), release_match.Matcher(us, eu)
    text = translate_game.KNOWN_ENTRIES.read_text(encoding="utf-8").splitlines()
    for number, line in enumerate(text, 1):
        words = line.split("#", 1)[0].split()
        if not words:
            continue
        thumb = words[2] == "thumb"
        modules = None
        if len(words) > 3:
            modules = [n for w in words[3][3:].split(",") for n in translate_game.module_names(w)]
        e, u = int(words[0], 16), int(words[1], 16)
        names = [n for n, _, _ in eu.place(e, thumb) if modules is None or n in modules]
        if not names:
            out.append((number, line, "no module holds the European place"))
        for name in names:
            there = to_us.find(e, thumb, module=name)
            if not there or there[0][1] != u:
                found = f"{there[0][1]:#010x}" if there else "nothing"
                out.append((number, line, f"in {name} the European code is at {found} in the American"))
                continue
            back = to_eu.find(u, thumb, module=name)
            if not back or back[0][1] != e:
                out.append((number, line, f"in {name} the American code is not found back at {e:#010x}"))
    return out


def resumes_of(task: tuple) -> dict:
    """{(address, thumb): function}: where translated code is entered inside
    the functions of the task's module (with its entries as discovery left
    them), at the places a thread can be resumed (translate_game.resume_entries,
    with the task's functions that return twice), each with the function
    (address, thumb) it is in; of functions that read as code throughout."""
    module, twice = task
    found = arm_analysis.find_functions(translate_game.image_of(module), module["entries"], scan_pointers=True)
    # A function with an undefined instruction is bytes read as code (data,
    # or ARM code read as Thumb): its loops differ in each release.
    return {(address, key[1]): key for key, places in translate_game.resume_entries(module, found, twice).items()
            if not any(i.kind == "undef" for i in found[key].insns.values()) for address in places}


def functions(folder: Path, jobs: int) -> tuple:
    """(Code, {module name: {(address, thumb)}} three times) of the code in
    folder: the functions, the starts taken from calls into memory that
    several overlays share (translate_game.analyse), and the places inside
    the functions where translated code is entered too (resumes_of)."""
    modules = translate_game.plan_modules(folder)
    found, _ = translate_game.discover(modules, jobs)
    if found is None:
        raise SystemExit(f"error: the functions of {folder} did not settle")
    keys = {name: set(map(tuple, r["keys"])) for name, r in found.items()}
    own = {m["name"]: set(map(tuple, m["entries"])) for m in modules}
    offered = {name: set(map(tuple, r["entries"])) - own[name] for name, r in found.items()}
    for m in modules:
        m["entries"] = [tuple(e) for e in found[m["name"]]["entries"]]
    twice = frozenset(tuple(k) for r in found.values() for k in r["twice"])
    resumes = dict(zip([m["name"] for m in modules],
                       translate_game.run_all(resumes_of, [(m, twice) for m in modules], jobs)))
    return release_match.Code(folder), keys, offered, resumes


def missing(src, src_keys: dict, dst, dst_keys: dict) -> tuple:
    """([(module, address, thumb, address in dst)] translated in src and not in dst,
    number of src functions whose code was not found in dst, {(module, address, thumb)}
    translated in both)."""
    matcher = release_match.Matcher(src, dst)
    out, not_found, both = [], 0, set()
    for name in sorted(src_keys):
        have = dst_keys.get(name, set())
        for address, thumb in sorted(src_keys[name]):
            places = matcher.find(address, thumb, module=name)
            if not places:
                not_found += 1
                continue
            other = places[0][1]
            # Where the releases' code differs a little (an instruction more
            # at a function's start), the place matched can be a few bytes
            # from the function's start in the other.
            if not any((other + d, thumb) in have for d in range(-NEAR, NEAR + 1, 2)):
                out.append((name, address, thumb, other))
            else:
                both.add((name, address, thumb))
    return out, not_found, both


def extract(program: Path, rom: Path, folder: Path) -> None:
    result = subprocess.run([str(program), "--extract-code", str(rom), str(folder)],
                            capture_output=True, text=True, check=False)
    if result.returncode != 0:
        raise SystemExit(f"error: {program} --extract-code {rom} failed:\n{result.stdout}{result.stderr}")


def main(argv: list) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], allow_abbrev=False)
    parser.add_argument("--eu-code", type=Path, help="the European release's program code")
    parser.add_argument("--us-code", type=Path, help="the American release's program code")
    parser.add_argument("--program", "--binary", type=Path, help="Silver Dawn, to extract the code of the ROMs")
    parser.add_argument("--eu", type=Path, help="the European ROM (BO5P)")
    parser.add_argument("--us", type=Path, help="the American ROM (BO5E)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--most", type=int, default=40, help="differences listed of each release")
    parser.add_argument("--allowed", type=int, default=ALLOWED,
                        help=f"differences each release may have (default {ALLOWED})")
    parser.add_argument("--allowed-places", type=int, default=PLACES_ALLOWED,
                        help=f"places inside functions each release may enter alone (default {PLACES_ALLOWED})")
    # The release check (tools/check_both_releases.sh) passes its own options
    # too: those of no use here are left alone.
    args, _ = parser.parse_known_args(argv)
    temp = None
    try:
        if args.eu_code and args.us_code:
            eu_folder, us_folder = args.eu_code, args.us_code
        elif args.program and args.eu and args.us:
            temp = Path(tempfile.mkdtemp(prefix="silver-dawn-compare-"))
            eu_folder, us_folder = temp / "eu", temp / "us"
            extract(args.program, args.eu, eu_folder)
            extract(args.program, args.us, us_folder)
        else:
            parser.error("give --eu-code and --us-code, or --binary with --eu and --us")
        for folder, code in ((eu_folder, "BO5P"), (us_folder, "BO5E")):
            game = translate_game.read_manifest(folder / "manifest.txt")["game"]
            if game != code:
                print(f"error: {folder} is the code of {game or 'an unknown release'}, not of {code}",
                      file=sys.stderr)
                return 1
        eu, eu_keys, eu_offered, eu_resumes = functions(eu_folder, args.jobs)
        us, us_keys, us_offered, us_resumes = functions(us_folder, args.jobs)
        wrong = check_entries(eu, us)
        print(f"known entries: {len(wrong)} places not the same code in both releases")
        for number, line, why in wrong[:args.most]:
            print(f"  known_entries.txt:{number}: {line.split('#', 1)[0].strip()}: {why}")
        failed = bool(wrong)
        for (name, src, src_keys, offered, src_resumes, dst, dst_keys, dst_resumes, other) in (
                ("European", eu, eu_keys, eu_offered, eu_resumes, us, us_keys, us_resumes, "American"),
                ("American", us, us_keys, us_offered, us_resumes, eu, eu_keys, eu_resumes, "European")):
            total = sum(len(v) for v in src_keys.values())
            gaps, not_found, alike = missing(src, src_keys, dst, dst_keys)
            # A call into memory that several overlays share is offered to each
            # of them and taken where the bytes read as code. Such a start is
            # one overlay's call landing in another's code, at a place that
            # depends on how far each moved: a different place in each
            # release, and no place the game enters. They are counted, not
            # refused.
            chance = [g for g in gaps if (g[1], g[2]) in offered.get(g[0], ())]
            gaps = [g for g in gaps if (g[1], g[2]) not in offered.get(g[0], ())]
            print(f"{name} release: {total} functions; {total - not_found - len(gaps) - len(chance)} translated "
                  f"in the {other} too, {len(gaps)} not, {len(chance)} others started by calls into shared "
                  f"memory, {not_found} whose code the {other} has not")
            for module, address, thumb, there in gaps[:args.most]:
                print(f"  {module} {address:#010x} {'thumb' if thumb else 'arm'}: "
                      f"not translated at {there:#010x} in the {other}")
            failed = failed or len(gaps) > args.allowed
            # The places inside the functions where translated code is
            # entered too (where a thread is resumed), of the functions
            # translated in both: each must be a place translated code
            # starts at in the other release, inside a function or as one.
            starts = {n: dst_keys.get(n, set()) | set(dst_resumes.get(n, {})) for n in set(dst_keys) | set(dst_resumes)}
            inside = {n: {p for p, fn in r.items() if (n, *fn) in alike} for n, r in src_resumes.items()}
            places, places_not_found, _ = missing(src, inside, dst, starts)
            total = sum(len(v) for v in inside.values())
            print(f"{name} release: {total} places inside the functions translated in both where translated "
                  f"code is entered too; {total - places_not_found - len(places)} in the {other} too, "
                  f"{len(places)} not, {places_not_found} whose code the {other} has not")
            for module, address, thumb, there in places[:args.most]:
                print(f"  {module} {address:#010x} {'thumb' if thumb else 'arm'}: "
                      f"not entered at {there:#010x} in the {other}")
            failed = failed or len(places) > args.allowed_places
        print("FAIL: the releases are not translated alike" if failed else "OK: both releases translated alike")
        return 1 if failed else 0
    finally:
        if temp is not None:
            shutil.rmtree(temp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
