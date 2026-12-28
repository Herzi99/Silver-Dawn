#!/usr/bin/env python3
"""Checks that every text the program shows has a translation in each language.

It reads the program's sources for the texts given to i18n::tr, trf and the
launcher's and menus' helpers that translate what they are given, and the
tables of German, Italian, French and Spanish (src/core/i18n_de.cpp,
i18n_it.cpp, i18n_fr.cpp, i18n_es.cpp). A text with no entry in one of them,
an entry whose {0} … or %s … differ from its English, or a character the
program's own font lacks (it has Latin-1, but no non-breaking space), is a
failure.

  python tools/check_translations.py            check (exit 1 on a failure)
  python tools/check_translations.py --missing  print the texts with no entry
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ["src/app/launcher.cpp", "src/app/settings_book.cpp", "src/app/controls_page.cpp",
           "src/app/game_screen.cpp", "src/app/menu_widgets.cpp", "src/ui/message_dialog.cpp",
           "src/app/clip_recorder.cpp"]
TABLE = ROOT / "src/core/i18n_de.cpp"
TABLE_IT = ROOT / "src/core/i18n_it.cpp"
# Every language's table, by the language's name.
TABLES = {"German": TABLE, "Italian": TABLE_IT, "French": ROOT / "src/core/i18n_fr.cpp",
          "Spanish": ROOT / "src/core/i18n_es.cpp"}

# Call name -> the arguments (from 0) whose literals are shown translated.
CALLS = {
    "i18n::tr": (0,), "i18n::trf": (0,), "i18n::fill": (0,),
    "heading": (0,), "note": (0,), "explain": (0,), "button": (0,), "small_button": (0,),
    "heading_text": (0,), "coloured": (1,), "requirement": (1, 2), "line": (0, 1, 2),
    "menu::label": (1,), "menu::action_button": (1,), "menu::choice_button": (1,),
    "finish_build": (1,), "begin_line": (0, 1), "draw_group": (0,), "menu::small_text": (1,),
    "failed": (0,), "refuse": (0,), "menu::title": (1,), "menu::heading": (1,), "menu::gold_button": (1,), "menu::ribbon_button": (1,), "menu::result": (2,),
    "offer": (1, 2), "menu::hold_button": (1,), "menu::progress_button": (1,), "menu::toggle_switch": (0,),
}
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')


def unescape(text):
    return re.sub(r'\\(u[0-9a-fA-F]{4}|.)', lambda m: chr(int(m.group(1)[1:], 16)) if m.group(1)[0] == 'u'
                  else {'n': '\n', 't': '\t'}.get(m.group(1), m.group(1)), text)


def strip_comments(src):
    out, i, n = [], 0, len(src)
    while i < n:
        if src.startswith("//", i):
            i = src.find("\n", i)
            if i < 0: break
        elif src[i] == '"':
            j = i + 1
            while src[j] != '"':
                j += 2 if src[j] == '\\' else 1
            out.append(src[i:j + 1]); i = j + 1
        elif src[i] == "'":
            j = i + 1
            while src[j] != "'":
                j += 2 if src[j] == '\\' else 1
            out.append(src[i:j + 1]); i = j + 1
        else:
            out.append(src[i]); i += 1
    return "".join(out)


def top_level_literals(arg):
    """The texts of an argument's literals outside nested calls; adjacent ones joined."""
    texts, depth, i, current = [], 0, 0, None
    while i < len(arg):
        c = arg[i]
        if c == '"':
            m = LITERAL.match(arg, i)
            if depth == 0:
                current = (current or "") + unescape(m.group(1))
            i = m.end(); continue
        if not c.isspace() and current is not None:
            texts.append(current); current = None
        if c in "([{": depth += 1
        elif c in ")]}": depth -= 1
        i += 1
    if current is not None: texts.append(current)
    return texts


def split_arguments(src, start):
    """The arguments of the call whose '(' is at start."""
    args, depth, i, begin = [], 0, start, start + 1
    while True:
        c = src[i]
        if c == '"':
            i = LITERAL.match(src, i).end(); continue
        if c in "([{": depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                args.append(src[begin:i]); return args
        elif c == "," and depth == 1:
            args.append(src[begin:i]); begin = i + 1
        i += 1


def statement(src, start):
    """The source from start to the end of its statement (the ';' outside literals)."""
    i = start
    while src[i] != ";":
        i = LITERAL.match(src, i).end() if src[i] == '"' else i + 1
    return src[start:i]


def shown_texts():
    found = {}
    for name in SOURCES:
        src = strip_comments((ROOT / name).read_text(encoding="utf-8"))
        for call, positions in CALLS.items():
            for m in re.finditer(r'(?<![\w:.>])' + re.escape(call) + r'\s*\(', src):
                args = split_arguments(src, m.end() - 1)
                for p in positions:
                    if p < len(args):
                        for t in top_level_literals(args[p]):
                            found.setdefault(t, name)
        # Texts kept in a variable first: constexpr templates, hints, the pages' lists.
        for m in re.finditer(r'(?:constexpr const char\* k\w+|const char\* \w+_hint) = ', src):
            for t in top_level_literals(statement(src, m.end())): found.setdefault(t, name)
        for m in re.finditer(r'\} pages\[\] = \{(.*?)\};', src, re.S):
            for t in LITERAL.findall(m.group(1)): found.setdefault(unescape(t), name)
    return {t: n for t, n in found.items() if re.search(r"[A-Za-z]{2}", t) and "##" != t[:2]}


def table(path=TABLE):
    src = strip_comments(path.read_text(encoding="utf-8"))
    entries = {}
    for m in re.finditer(r'\{\s*((?:"(?:[^"\\]|\\.)*"\s*)+),\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\}', src):
        english = "".join(unescape(t) for t in LITERAL.findall(m.group(1)))
        german = "".join(unescape(t) for t in LITERAL.findall(m.group(2)))
        entries[english] = german
    return entries


def marks(text):
    return sorted(re.findall(r"\{\d\}", text)), re.findall(r"%[-+ #0]*\d*(?:\.\d+)?(?:l|ll|z|PRIu64)?[a-zA-Z]", text)


def main():
    texts, german = shown_texts(), table()
    label = lambda t: t.split("##")[0] if "##" in t else t
    missing = sorted({label(t) for t in texts if label(t) not in german and label(t).strip()})
    if "--missing" in sys.argv:
        for t in missing: print(t)
        return 0
    problems, sizes = [], []
    for name, path in TABLES.items():
        entries = table(path)
        sizes.append(f"{len(entries)} {name}")
        problems += [f"no {name} for: {t!r}" for t in sorted({label(t) for t in texts if label(t) not in entries and label(t).strip()})]
        problems += [f"{e!r}: the {name} has entries the German has not" for e in entries if e not in german]
        problems += [f"{e!r}: no {name} for this German entry" for e in german if e not in entries]
        for english, translated in entries.items():
            if marks(english) != marks(translated):
                problems.append(f"{english!r}: the {name} has other places for arguments")
            odd = sorted({c for c in translated if ord(c) > 0xFF or c == "\xa0"})
            if odd:
                problems.append(f"{english!r}: the {name} has characters the program's font lacks: {odd}")
    for p in problems: print(p)
    print(f"{len(texts)} texts; in the tables: {', '.join(sizes)}; {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
