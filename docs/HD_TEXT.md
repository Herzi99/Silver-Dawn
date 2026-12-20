# HD text

The game's text drawn again at the window's resolution, in M PLUS 1p
(Medium; SIL Open Font Licence), in place of the DS's 12-pixel font
(Settings, Picture: HD text). Built for the speech bubbles (`app/hd_text.h`,
`gfx/text_finder.h`); what follows is how, and what is still to come.

## What the game draws

The speech bubbles use `data/font/kiaro1212.dat` (NFTR, one bit a pixel,
cells 11 by 12, baseline 11; `assets::Font` reads it). The bubble itself is
3D; its text is drawn into the tiles of the main engine's background 1 (16
colours), one glyph after another at its advance, in one ink colour of the
layer's palette (seen: palette 15, entry 8, near black; entry 9, white,
beside it).

## Finding the text

Matching the font's glyphs against the layer's pixels, left to right, finds
the letters and where each begins. Tried on a captured bubble ("Nah, gedreht,
flacher."), it read the whole line correctly once the search was kept to
the bubble's inside; glyphs that look the same in the font (`l` and `I`) are
told apart by the letters around them. Spaces are the gaps wider than a
glyph's own.

Done on the layer itself, not on the screen as shown, it works the same
whether the processor or the graphics hardware draws the 2D (the GPU path
has no picture on the processor): the text layer is decoded from video memory
(`nds::Display::video_2d()`, the frame's own copy), only where it changed.

## Drawing it again

1. Where text is found the layer is left out of the picture
   (`nds::DisplayEngine::set_hidden_backgrounds`), so the DS's letters are
   gone (the bubble is 3D and stays as it is).
2. The text found is drawn over the screen at the window's resolution:
   each run of letters starting where its first letter starts, on the
   font's baseline, at the size that gives the run the width it had, in the
   ink's colour.

A message that the game is still writing letter by letter is found anew
each frame, so the HD text grows with it. Text with an outline (the menus'
names) needs the outline drawn as well; icons and numbers in other fonts
are left as they are at first.

## Still to find out

- Which layers hold text in battles and the menus, and which of their
  palette entries are the ink.
- The other fonts (`LC1212`, `kiaro1010`, `kiaro0808`) where the game uses
  them, and their glyphs that are alike.
- Text that scrolls or fades (the bubbles' opening), and the cost of the
  search with many lines on the screen.
