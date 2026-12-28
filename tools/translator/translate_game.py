#!/usr/bin/env python3
"""Translate a whole game's ARM9 program code to C++.

usage: translate_game.py <code directory> <output directory> [--jobs N]

The code directory is what `bdtool extract --code` writes: arm9.bin, the
overlay files and manifest.txt, which says where each of them loads.

Each program file becomes a module: the main program (with the blocks its
start-up code copies elsewhere) and one module per overlay. Output:

  <module>/functions.h, <module>/code_NNN.cpp   the translated functions
  table.cpp      every function by address, with the overlay it belongs to
                 and the code bytes it was translated from, and the places
                 inside functions where a thread can be resumed, each an
                 entry into its function's translation
  report.txt     what was found, module by module

Two rules matter for correctness and differ from translating one image:

* A function in one module may only be reached from another. Call targets
  that fall outside the calling module are therefore added as entry points to
  every module that could be loaded at that address, until nothing new turns
  up.

* Several overlays can share an address range, though only one is loaded at a
  time. A call is bound directly to a function only when a single module can
  ever occupy the target address. Otherwise it goes through the run-time,
  which picks the translation whose code is actually in memory.
"""
import argparse
import struct
import sys
import time
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from dslab import arm_analysis, arm_lift  # noqa: E402

FUNCTIONS_PER_FILE = 200
MODULE_MAGIC = b"\x21\x06\xC0\xDE\xDE\xC0\x06\x21"


class ManifestError(ValueError):
    pass


def read_manifest(path: Path) -> dict:
    """{'arm9': {...}, 'overlays': [{...}], 'bios9': {...} or None, 'game': 'BO5P' or None}
    with integer fields. 'game' is the ROM's game code, from the line
    `game code=BO5P version=0`, when the manifest has it and the version is 0."""
    out = {"arm9": None, "overlays": [], "bios9": None, "game": None}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        kind, *pairs = line.split()
        fields = {}
        for pair in pairs:
            key, sep, value = pair.partition("=")
            if not sep:
                raise ManifestError(f"{path}:{number}: expected key=value, got {pair!r}")
            fields[key] = value if key in ("file", "code") else int(value, 0)
        try:
            if kind == "game":
                out["game"] = fields["code"] if fields.get("version", 0) == 0 else None
            elif kind == "arm9":
                out["arm9"] = {k: fields[k] for k in ("load", "entry", "file")}
            elif kind == "overlay9":
                out["overlays"].append({k: fields[k] for k in
                                        ("id", "load", "size", "bss", "init_start", "init_end", "file")})
            elif kind == "bios9":
                out["bios9"] = {k: fields[k] for k in ("load", "entry", "file")}
            elif kind != "arm7":
                raise ManifestError(f"{path}:{number}: unknown entry {kind!r}")
        except KeyError as exc:
            raise ManifestError(f"{path}:{number}: missing field {exc}") from exc
    if out["arm9"] is None:
        raise ManifestError(f"{path}: no arm9 entry")
    return out


def split_arm9(data: bytes, load: int) -> list:
    """[(name, address, bytes)]: the main block and the blocks the start-up code copies elsewhere.

    The SDK start-up parameters (found by their marker words) give a list of
    such blocks: for each, its destination address, size and zero-filled size.
    Their contents follow the main block in the file. Code in them runs at the
    destination address, so that is the address it must be translated for.
    Layout as in DS Asset Lab's arm_code.split_sections.
    """
    whole = [("main", load, data)]
    pos = data.find(MODULE_MAGIC)
    while pos != -1 and (pos % 4 != 0 or pos < 0x1C):
        pos = data.find(MODULE_MAGIC, pos + 4)
    if pos == -1:
        return whole
    params = pos - 0x1C
    list_start, list_end, data_start = struct.unpack_from("<3I", data, params)
    main_len = data_start - load
    if not 0 < main_len <= len(data) or list_start > list_end or not load <= list_start \
            or list_end - load > len(data):
        return whole
    sections = [("main", load, data[:main_len])]
    offset, entry = main_len, list_start - load
    while entry + 12 <= list_end - load:
        address, size, _bss = struct.unpack_from("<3I", data, entry)
        entry += 12
        if offset + size > len(data):
            break
        sections.append((f"autoload_{len(sections)}", address, data[offset:offset + size]))
        offset += size
    return sections


# Places the game was seen to enter where no translation started: jumps through
# tables and pointers that the analysis cannot follow. Addresses only, collected
# from Silver Dawn's not-native logs (tools/gamebuilder/harvest_entries.py).
# Each line holds the place in both releases, the European (BO5P) first, then
# the American (BO5E), where the same code lies a little lower: the same
# entry in each, so that both releases' libraries translate the same code.
KNOWN_ENTRIES = Path(__file__).with_name("known_entries.txt")
RELEASES = ("BO5P", "BO5E")


def plan_modules(code_dir: Path, known: Path | None = KNOWN_ENTRIES) -> list:
    """The modules to translate, with their entry points (and the known entries
    of `known`, unless it is None)."""
    manifest = read_manifest(code_dir / "manifest.txt")
    release = manifest["game"]
    arm9 = manifest["arm9"]
    modules = [{
        "name": "arm9", "prefix": "f", "overlay": -1,
        "regions": split_arm9((code_dir / arm9["file"]).read_bytes(), arm9["load"]),
        "entries": [(arm9["entry"] & ~1, bool(arm9["entry"] & 1))],
    }]
    for ov in manifest["overlays"]:
        data = (code_dir / ov["file"]).read_bytes()
        if ov["size"]:
            data = data[:ov["size"]]
        # An overlay's known entry points are its static initialisers.
        entries = []
        for address in range(ov["init_start"], ov["init_end"], 4):
            offset = address - ov["load"]
            if 0 <= offset <= len(data) - 4:
                (pointer,) = struct.unpack_from("<I", data, offset)
                if pointer:
                    entries.append((pointer & ~1, bool(pointer & 1)))
        modules.append({"name": f"overlay9_{ov['id']:04d}", "prefix": f"o9_{ov['id']:03d}",
                        "overlay": ov["id"], "regions": [("main", ov["load"], data)], "entries": entries})
    # Silver Dawn's own BIOS code (src/nds/bios_rom.S), when the code folder
    # has it: its interrupt entry then runs natively too.
    bios = manifest["bios9"]
    if bios is not None:
        modules.append({"name": "bios9", "prefix": "b9", "overlay": -1,
                        "regions": [("main", bios["load"], (code_dir / bios["file"]).read_bytes())],
                        "entries": [(bios["entry"] & ~1, bool(bios["entry"] & 1))]})
    for m in modules:
        m["ranges"] = [(start, start + len(data)) for _, start, data in m["regions"]]
    if known is not None:
        add_known_entries(modules, release, known)
    return modules


def read_known_entries(path: Path = KNOWN_ENTRIES, release: str | None = None) -> list:
    """[(address, thumb, modules)] of one release (a game code of RELEASES);
    none for another. modules is None (every module whose memory holds the
    address) or the names of the modules the entry is for."""
    entries = []
    if release not in RELEASES or not path.is_file():
        return entries
    column = RELEASES.index(release)
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        text = line.split("#", 1)[0].split()
        if not text:
            continue
        modules = None
        if len(text) == len(RELEASES) + 2 and text[-1].startswith("in="):
            modules = frozenset(name for word in text.pop()[3:].split(",") for name in module_names(word))
        if len(text) != len(RELEASES) + 1 or text[-1] not in ("arm", "thumb"):
            raise ManifestError(f"{path}:{number}: expected '<BO5P address> <BO5E address> arm|thumb [in=...]'")
        try:
            address = int(text[column], 16)
        except ValueError:
            raise ManifestError(f"{path}:{number}: {text[column]!r} is not an address") from None
        entry = (address & ~1, text[-1] == "thumb", modules)
        if entry not in entries:
            entries.append(entry)
    return entries


def module_names(word: str) -> list:
    """Modules as known_entries.txt names them: arm9, bios9, an overlay's
    number, or a range of overlays (first-last)."""
    if word in ("arm9", "bios9"):
        return [word]
    first, _, last = word.partition("-")
    try:
        return [f"overlay9_{n:04d}" for n in range(int(first), int(last or first) + 1)]
    except ValueError:
        raise ManifestError(f"{word!r} names no module of the game") from None


def add_known_entries(modules: list, release: str | None, path: Path = KNOWN_ENTRIES) -> None:
    """Each known entry of the release goes to every module it is for whose
    memory holds its address and whose bytes there can be the start of an
    instruction of its kind."""
    for address, thumb, wanted in read_known_entries(path, release):
        for m in modules:
            if wanted is not None and m["name"] not in wanted:
                continue
            for _, start, data in m["regions"]:
                offset = address - start
                if 0 <= offset <= len(data) - (2 if thumb else 4) and (thumb or offset % 4 == 0):
                    if (address, thumb) not in m["entries"]:
                        m["entries"] = m["entries"] + [(address, thumb)]
                    break


def contains(module: dict, address: int) -> bool:
    return any(start <= address < end for start, end in module["ranges"])


def overlap(a: dict, b: dict) -> bool:
    return any(s1 < e2 and s2 < e1 for s1, e1 in a["ranges"] for s2, e2 in b["ranges"])


def image_of(module: dict):
    return arm_analysis.Image([arm_analysis.Region(n, s, d) for n, s, d in module["regions"]])


def decode_cleanly(image, address: int, thumb: bool):
    """The code at `address` if the bytes there read as a complete piece of code, else None.

    Used for call targets that arrive from another module at an address that
    several overlays share. The caller means one of those overlays; in the
    others the same address may hold data or the middle of something else.
    Reading it as code there would add a meaningless translation.
    """
    return arm_analysis.complete_code(image, address, thumb)


def analyse(module: dict) -> dict:
    """Function starts of one module, and the call targets that leave it."""
    image = image_of(module)
    entries = list(module["entries"])
    functions = arm_analysis.find_functions(image, entries, scan_pointers=True)
    # Entry points offered by other modules for a shared address are taken only
    # where they make sense here: not inside code this module already has (the
    # caller meant a different overlay, and translating from the middle would
    # only duplicate that code), and only if the bytes read as complete code.
    # They are considered lowest address first, each one adding to what is
    # covered, so several that fall in one block do not each translate it.
    covered = set()
    for fn in functions.values():
        covered.update(fn.insns)
    accepted = []
    for key in sorted(module.get("offered", ())):
        if key in functions or key[0] in covered:
            continue
        candidate = decode_cleanly(image, key[0], key[1])
        if candidate is not None:
            accepted.append(key)
            covered.update(candidate.insns)
    if accepted:
        entries += accepted
        functions = arm_analysis.find_functions(image, entries, scan_pointers=True)
    outside = set()
    for fn in functions.values():
        for target in fn.calls | fn.tails:
            if not image.contains(target[0]):
                outside.add(target)
    return {"name": module["name"], "keys": sorted(functions), "outside": sorted(outside),
            "entries": entries, "twice": sorted(k for k, fn in functions.items() if fn.returns_twice)}


def function_name(module: dict, key) -> str:
    return f"{module['prefix']}_{key[0]:08x}" + ("t" if key[1] else "")


class Resolver:
    """C++ name of a call target as seen from one module, or None for 'ask the run-time'."""

    def __init__(self, own: dict, direct: dict):
        self.own, self.direct = own, direct

    def __getitem__(self, key):
        return self.own[key]

    def get(self, key, default=None):
        return self.own.get(key) or self.direct.get(key, default)


def code_runs(fn, image) -> list:
    """[(address, length)]: the bytes a translation depends on, merged into runs.

    That is every instruction, and every constant the translation read from
    the image next to the code. The run-time compares these with memory to
    decide whether a translation applies to what is loaded.
    """
    spans = [(a, i.size) for a, i in fn.insns.items()]
    for i in fn.insns.values():
        address = arm_analysis.literal_address(i)
        if address is not None and image.word(address) is not None:
            spans.append((address, 4))
    spans.sort()
    runs = []
    for address, length in spans:
        if runs and address <= runs[-1][0] + runs[-1][1]:
            runs[-1][1] = max(runs[-1][1], address + length - runs[-1][0])
        else:
            runs.append([address, length])
    return [(a, n) for a, n in runs]


def lift(task: dict) -> dict:
    module, out = task["module"], Path(task["out"])
    image = image_of(module)
    functions = arm_analysis.find_functions(image, module["entries"], scan_pointers=True)
    keys = sorted(functions)
    own = {k: function_name(module, k) for k in keys}
    resolver = Resolver(own, {tuple(k): v for k, v in task["direct"]})
    folder = out / module["name"]
    folder.mkdir(parents=True, exist_ok=True)

    called = set()
    for fn in functions.values():
        for target in fn.calls | fn.tails:
            if target not in own and resolver.get(target):
                called.add(resolver.get(target))
    declarations = [f"void {own[k]}(ds::Cpu& c);" for k in keys] + [f"void {n}(ds::Cpu& c);" for n in sorted(called)]
    (folder / "functions.h").write_text(
        f"// {module['name']}: generated by translate_game.py.\n#pragma once\n#include \"ds_cpu.h\"\n"
        + "\n".join(declarations) + "\n", encoding="utf-8", newline="\n")

    resumes = resume_entries(module, functions, frozenset(map(tuple, task.get("twice", ()))))
    files = []
    for n in range(0, len(keys), FUNCTIONS_PER_FILE):
        parts = [f"// {module['name']}: generated by translate_game.py.", '#include "ds_cpu.h"',
                 '#include "functions.h"', "", "using ds::Cpu;", "using namespace ds;", ""]
        parts += [arm_lift.lift_function(functions[k], resolver, image, resumes.get(k))
                  for k in keys[n:n + FUNCTIONS_PER_FILE]]
        name = f"code_{n // FUNCTIONS_PER_FILE:03d}.cpp"
        (folder / name).write_text("\n".join(parts), encoding="utf-8", newline="\n")
        files.append(f"{module['name']}/{name}")

    # (address, name, runs, whether it has a flag "changed"): a place a
    # function is entered at needs none, as only the run-time enters there
    # (Machine::lookup), which compares the code each time it was written.
    table = []
    for k in keys:
        runs = code_runs(functions[k], image)
        table.append((k[0] | (1 if k[1] else 0), own[k], runs, True))
        table += [(at | (1 if k[1] else 0), name, runs, False) for at, name in sorted(resumes.get(k, {}).items())]
    return {
        "name": module["name"], "overlay": module["overlay"], "files": files, "table": table,
        "resume_entries": sum(len(r) for r in resumes.values()),
        "functions": len(keys), "thumb": sum(1 for k in keys if k[1]),
        "instructions": sum(len(f.insns) for f in functions.values()),
        # Code reached from two functions is translated in both, so the count
        # above exceeds the number of distinct instructions.
        "distinct": len({a for f in functions.values() for a in f.insns}),
        "bytes": sum(len(d) for _, _, d in module["regions"]),
        "covered": sum(i.size for i in {a: i for f in functions.values() for a, i in f.insns.items()}.values()),
        "unresolved": sum(len(f.unresolved) for f in functions.values()),
        "tables": sum(len(f.tables) for f in functions.values()),
        "cut_short": sum(1 for f in functions.values() if f.bad),
    }


def resume_entries(module: dict, functions: dict, twice: frozenset = frozenset()) -> dict:
    """{function key: {address: name}}: where each function can also be
    entered, the places a thread can be resumed at inside it
    (arm_analysis.resume_places, with `twice` the functions of every module
    that return twice) that no function of the module starts at.
    A place inside several functions goes to the first of them. Entering
    there runs the function's own translation from that place, so these
    entries add almost nothing to the library's size."""
    taken = set(functions)
    out = {}
    for key in sorted(functions):
        for place in sorted(arm_analysis.resume_places(functions[key], twice)):
            if place in taken:
                continue
            taken.add(place)
            out.setdefault(key, {})[place[0]] = f"{function_name(module, place)}r"
    return out


# The most processes at once. Python's process pool on Windows takes at most
# 61 (Windows waits on at most 64 handles at once, and the pool needs some of
# them itself), and more than 32 would not make the translation faster.
MOST_JOBS = 32


def run_all(function, tasks: list, jobs: int) -> list:
    jobs = min(jobs, MOST_JOBS)
    if jobs <= 1 or len(tasks) < 4:
        return [function(t) for t in tasks]
    with ProcessPoolExecutor(max_workers=jobs) as pool:
        return list(pool.map(function, tasks, chunksize=4))


def discover(modules: list, jobs: int = 1) -> tuple:
    """({module name: analyse() result}, rounds), or (None, rounds) when the
    set of functions does not settle: the functions of every module, call
    targets fed across modules until nothing new turns up. Updates each
    module's entries and offered entries."""
    by_name = {m["name"]: m for m in modules}
    found = {}
    pending = list(modules)
    rounds = 0
    while pending:
        rounds += 1
        for result in run_all(analyse, pending, jobs):
            found[result["name"]] = result
        additions = defaultdict(set)
        offers = defaultdict(set)
        for m in modules:
            for target in map(tuple, found[m["name"]]["outside"]):
                # A module cannot call into one that occupies its own memory.
                candidates = [o for o in modules
                              if o is not m and contains(o, target[0]) and not overlap(m, o)]
                for other in candidates:
                    if len(candidates) == 1:
                        # Only one module can be meant: the target is a function there.
                        if target not in other["entries"]:
                            additions[other["name"]].add(target)
                    elif target not in other.get("offered", ()):
                        offers[other["name"]].add(target)
        pending = []
        for name in set(additions) | set(offers):
            module = by_name[name]
            module["entries"] = module["entries"] + sorted(additions.get(name, ()))
            module["offered"] = sorted(set(module.get("offered", ())) | offers.get(name, set()))
            pending.append(module)
        if rounds > 20:
            return None, rounds
    return found, rounds


def _starts_of(task: tuple) -> set:
    module, twice = task
    functions = arm_analysis.find_functions(image_of(module), module["entries"], scan_pointers=True)
    places = {(address, key[1]) for key, entry in resume_entries(module, functions, twice).items()
              for address in entry}
    return set(functions) | places


def translated_starts(code_dir: Path, jobs: int = 1) -> set:
    """{(address, thumb)}: every place translated code of the code in
    `code_dir` starts at, as a library is translated: the functions of every
    module and the places inside them a thread can be resumed at."""
    modules = plan_modules(code_dir)
    found, _ = discover(modules, jobs)
    if found is None:
        raise ManifestError(f"{code_dir}: the set of functions did not settle")
    for m in modules:
        m["entries"] = [tuple(e) for e in found[m["name"]]["entries"]]
    twice = frozenset(tuple(k) for r in found.values() for k in r["twice"])
    return set().union(*run_all(_starts_of, [(m, twice) for m in modules], jobs))


def main(argv: list) -> int:
    parser = argparse.ArgumentParser(description="Translate a whole game's ARM9 program code to C++.")
    parser.add_argument("code_dir", type=Path)
    parser.add_argument("out_dir", type=Path)
    parser.add_argument("--jobs", type=int, default=1)
    args = parser.parse_args(argv[1:])
    started = time.time()
    try:
        modules = plan_modules(args.code_dir)
        release = read_manifest(args.code_dir / "manifest.txt")["game"]
        known = len(read_known_entries(release=release))
    except (OSError, ManifestError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    # --- Find the functions, feeding call targets across modules, to a fixed point ---
    found, rounds = discover(modules, args.jobs)
    if found is None:
        print("error: the set of functions did not settle", file=sys.stderr)
        return 1

    # --- Which targets may be called directly from another module ---
    # Only where exactly one module can ever occupy the address.
    owners = defaultdict(list)
    for m in modules:
        for key in map(tuple, found[m["name"]]["keys"]):
            occupants = [o for o in modules if contains(o, key[0])]
            if len(occupants) == 1:
                owners[key].append(function_name(m, key))
    direct = [(k, v[0]) for k, v in owners.items() if len(v) == 1]

    args.out_dir.mkdir(parents=True, exist_ok=True)
    for m in modules:
        m["entries"] = [tuple(e) for e in found[m["name"]]["entries"]]
    # The functions that return twice, of every module: a call to one of
    # another module's is a place to be resumed at too.
    twice = sorted({tuple(k) for r in found.values() for k in r["twice"]})
    results = run_all(lift, [{"module": m, "out": str(args.out_dir), "direct": direct, "twice": twice}
                             for m in modules], args.jobs)

    # --- The table the run-time looks functions up in ---
    lines = ["// Generated by translate_game.py.", '#include "translated_table.h"', ""]
    for r in results:
        lines += [f"void {name}(ds::Cpu& c);" + (f" extern ds::u8 {name}_changed;" if changed else "")
                  for _, name, _, changed in r["table"]]
    lines += ["", "namespace {", "const TranslatedRun runs[] = {"]
    entries, run_index = [], 0
    for r in results:
        # A function's places to be entered at have its runs: written once.
        written = {}
        for address, name, runs, changed in r["table"]:
            runs = tuple(map(tuple, runs))
            if runs not in written:
                lines.append("    " + " ".join(f"{{0x{a:08x}u, {n}u}}," for a, n in runs))
                written[runs] = run_index
                run_index += len(runs)
            entries.append((address, r["overlay"], name, written[runs], len(runs), changed))
    lines += ["};", "}  // namespace", "", "extern const TranslatedEntry translated_table[] = {"]
    for address, overlay, name, first, count, changed in sorted(entries, key=lambda e: (e[0], e[1])):
        flag = f"&{name}_changed" if changed else "nullptr"
        lines.append(f"    {{0x{address:08x}u, {name}, {overlay}, runs + {first}, {count}u, {flag}}},")
    lines += ["    {0xFFFFFFFFu, nullptr, -1, nullptr, 0u},", "};", ""]
    (args.out_dir / "table.cpp").write_text("\n".join(lines), encoding="utf-8", newline="\n")

    total = {k: sum(r[k] for r in results) for k in
             ("functions", "thumb", "instructions", "distinct", "bytes", "covered", "unresolved", "tables",
              "cut_short", "resume_entries")}
    report = [f"release: {release or 'not known'}, {known} known entries", f"modules: {len(results)}", f"rounds of cross-module discovery: {rounds}",
              f"functions: {total['functions']} ({total['thumb']} Thumb)",
              f"places inside them a thread can be resumed at, entered there: {total['resume_entries']}",
              f"instructions translated: {total['instructions']} ({total['distinct']} distinct)",
              f"program bytes covered by them: {total['covered']} of {total['bytes']}",
              f"jump tables recognised: {total['tables']}", f"computed jumps not followed: {total['unresolved']}",
              f"functions cut short: {total['cut_short']}",
              f"functions callable directly from other modules: {len(direct)}",
              f"seconds: {time.time() - started:.1f}", "",
              "module  functions  thumb  instructions  distinct  bytes-covered  bytes  jump-tables  "
              "computed-jumps  cut-short"]
    report += [f"{r['name']}  {r['functions']}  {r['thumb']}  {r['instructions']}  {r['distinct']}  "
               f"{r['covered']}  {r['bytes']}  {r['tables']}  {r['unresolved']}  {r['cut_short']}"
               for r in results]
    (args.out_dir / "report.txt").write_text("\n".join(report) + "\n", encoding="utf-8", newline="\n")
    print("\n".join(report[:12]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
