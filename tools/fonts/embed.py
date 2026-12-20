#!/usr/bin/env python3
"""Puts the HD text's font (third_party/mplus1p/MPLUS1p-Medium-Latin.ttf) into
src/app/hd_text_font.h as bytes, so that the program carries it.

The file is M PLUS 1p Medium (SIL Open Font Licence, third_party/mplus1p/OFL.txt)
cut down to the Latin letters the game's languages use, made with:

  pyftsubset MPLUS1p-Medium.ttf --unicodes="U+0020-007E,U+00A0-017F,U+2010-2027,U+2030-203A,U+20AC,U+2122" \\
      --layout-features='*' --output-file=MPLUS1p-Medium-Latin.ttf

Run this after the font changes; `--check` says whether the header is as the
font makes it.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
FONT = ROOT / "third_party" / "mplus1p" / "MPLUS1p-Medium-Latin.ttf"
HEADER = ROOT / "src" / "app" / "hd_text_font.h"


def make() -> str:
    data = FONT.read_bytes()
    lines = ["// Made by tools/fonts/embed.py from third_party/mplus1p/MPLUS1p-Medium-Latin.ttf",
             "// (M PLUS 1p Medium, SIL Open Font Licence: third_party/mplus1p/OFL.txt). Do not edit.",
             "#pragma once", "", "#include <cstddef>", "#include <cstdint>", "", "namespace bd::app {", "",
             "inline constexpr std::uint8_t kHdTextFont[] = {"]
    for i in range(0, len(data), 20):
        lines.append("    " + ", ".join(str(b) for b in data[i:i + 20]) + ",")
    lines += ["};", "inline constexpr std::size_t kHdTextFontSize = sizeof kHdTextFont;", "", "}  // namespace bd::app", ""]
    return "\n".join(lines)


if __name__ == "__main__":
    text = make()
    if "--check" in sys.argv:
        same = HEADER.exists() and HEADER.read_text() == text
        print("hd_text_font.h is up to date" if same else "hd_text_font.h is out of date: run tools/fonts/embed.py")
        sys.exit(0 if same else 1)
    HEADER.write_text(text)
