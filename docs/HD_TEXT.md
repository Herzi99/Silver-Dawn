# HD text

The game's text drawn again at the window's resolution, in M PLUS 1p
(Medium; SIL Open Font Licence), in place of the DS's small fonts
(Settings, Picture: HD text): the speech bubbles, the menus, the shops and
the battles, on both screens (`app/hd_text.h`, `gfx/text_reader.h`,
`gfx/text_finder.h`).

## What the game draws

The game draws its text into the tiles of its 2D backgrounds (16 colours)
and into sprites, one glyph after another at its advance and one pixel more
(`TextFinder::kTracking`), in one ink colour of the palette, mostly with an
outline (all round) or a shadow (right and down) of another colour:

| Font (`data/font/`) | Cell | Seen in |
| --- | --- | --- |
| `kiaro1212.dat` | 11 by 13 | speech bubbles (main background 1), names of places (map, second engine) |
| `kiaro1010.dat` | 10 by 10 | the bar of help at a menu's foot (main background 1, cut by the screen's edge), "Außen" on the map |
| `kiaro0808.dat` | 8 by 8 | the party's names, HP/PP numbers, lists of Psynergy and items, coins, battle messages |
| `LC*.dat`, `kodaigo`, `nakrubi*` | | not seen in the German game (`LC` has 1730 glyphs; not read) |

Seen layers (German ROM, test save):

- Field menu: main background 1 (party panel with names, bars and numbers,
  coins, the help bar), second engine background 0 (the party's panels with
  their Psynergy); the menu's label ("Psynergy") and the bar "Mit L oder R
  verknüpfen" are sprites; frames and windows are 3D.
- A menu's page under a list: the field behind it is a display capture in a
  bitmap background (blurred), with the party panel in it as pixels: not
  read.
- Battles: main background 1 holds the names, HP/PP and messages, but the
  main engine does not show it as such: frames alternate between drawing
  the 3D scene (background 1 empty then) and showing a bank of video memory
  directly (display mode 2), a capture the text reaches the screen through.
  The Djinn counts are single digits.
- Field: the map's place names on the second engine's background 0.

The fonts' private-use characters (U+F300 on) are pictures, such as the
two halves of "KP"/"PP" (HP/PP): the HD font has none, so a run with one
is left as the DS draws it.

## Finding the text

As each picture begins (its first line, the game's vertical blank done: a
battle changes its layers there each frame), each tiled background (16
colours) of both engines and the sprites of each
(not turned, not bitmaps) are read from video memory as a picture of palette
indexes, 16 rows more above and below the screen (a line at the screen's
edge is read whole). This is done again only where something changed: the
registers, the writes to the video memory pages the layer reads
(`VideoMemory::page_writes`), the sprites' attributes; and all once every
60 frames.

`gfx::TextReader` takes each colour of a picture with 12 pixels or more
(at most 12 colours, the most used first; not a colour most of whose pixels
are inside a patch of it, a fill), takes out its underlines (a row of 10 or
more with no ink just above or below, but not one as wide as a font's dash:
an em dash is such a row), and has every font read it. The fonts draw most
letters alike: `kiaro1212.dat` reads most of a line of `kiaro1010.dat`, all
but the letters it draws otherwise (the Djinn menu's question "Trotzdem
geben?" read as "T otz lem eben", the r, d, g and ? left as the DS's
pixels). So where the runs of two fonts share pixels, the one that reads the
larger share of the ink in its place is taken (then the one that reads
more, then the larger font); what is taken is out, and the rest is read
again (up to three times), for a line found only alone.
`gfx::TextFinder` reads in blocks of columns apart by two cells or
more (a number beside a column of names need not be at the same height);
in each, each band of rows with ink is a line (with a dot or an accent a
row or two of no ink above it, as an i's or an í's in a line with no taller
letter: "einen" was read "e nen", "maní" "man"): the cell is tried at every
height, and at each column where ink begins only the glyphs whose first
column matches it are tried (`by_first_`); of those that fit, the one with
the most ink, then the one with no other ink in its columns (an apostrophe,
not a diaeresis that takes in the next t's crossbar: "don't" was read
"don¨."). The game draws each glyph its bearing past the pen and the next
one a pixel past its advance: a gap of half a space more than
the tracking is a space; one wider than a space and two pixels starts a new
run (a menu's columns). A run counts as text if half of it or more is letters or digits,
at least two (or a digit alone with an outline), and none of it a
private-use picture.

Around a run's letters, the colour most often next to them is its outline
if it is on half or more of those pixels, above and left of the letters too
(a number on a bar has its outline cut where the bar is); else, right of and
under them, its shadow. If that colour goes on beyond (a ground the letters
are drawn on) the run is left alone: nothing would show where its letters
were. The pixels of the letters, their outline and their underline are the
text's.

Glyphs that look the same (`TextFinder::alike()`, from the fonts: `I` and
`l`, the quotes, `x` and `×`, `>` and `›`, the en dash and the soft hyphen)
are told apart by the gap before them where their bearings differ (the one
set as the game sets letters), the one before changed where only another of
its group is set so before this one (a closing quote of a long advance, not
an apostrophe), a soft hyphen taken for the dash, by the case of the letter
before, and by looking the run up in main memory, where the game
keeps its texts (UTF-16): near where the last was found, and for a bubble's
run, once a frame at most, all of it.

## Leaving the text out

`nds::DisplayEngine::set_hidden_pixels`: for each engine, line and layer
(backgrounds 0 to 3, sprites) a bit a pixel, by where the game placed it
(a sprite or an area the widescreen HUD moves is left out where it is
drawn). The processor's 2D drawing skips those pixels; for the graphics
hardware they go with the frame (`Frame2D::hidden`, after the HUD's words;
a line that has any is marked in word 16) to `engine2d.frag`. Only the
text's own pixels go: the rest of the layer (frames, bars, icons) is drawn
as the game has it, and what is under a letter shows through as it does
between letters. While the game captures the main engine's picture (a menu
keeps the field under it so) nothing is left out, so that the capture has
its text.

## Drawing it again

A text is drawn anew only where it shows as the game has it: the engine's
picture shown as such (display mode 1), no window made by sprites, all of
it inside the windows where its layer shows, no layer over it that is not
read (the 3D layer, a bitmap), and sprites or backgrounds over at most a
quarter of its pixels. Alpha blending on its layer is taken as the text's
alpha; a brighter or darker effect and the master brightness (fades) are
applied to its colours.

Each run is drawn where its first letter began on the DS, a number where
it ended (the game sets numbers to the right), on its font's baseline, in
its ink's colour over its outline (drawn at the outline's neighbours, 0.8 of
a DS pixel off) or shadow, clipped to its screen, moved as the widescreen
HUD moves it. Each font has one size, the one that sets a sample of
ordinary text as wide as that font does (a size of each run's own would
wobble as a message is written letter by letter); a run that would come out
more than an eighth wider than on the DS is made smaller to fit (a menu's
columns). Runs of another colour on one line that follow each other
closely (a highlighted word in its sentence) are set one after the other.
Underlines are drawn under the word they belong to, as wide as it is
drawn. On a small screen the outline is no thicker than the HD letters'
strokes, and the letters are drawn twice, half a pixel apart.

## What is not drawn anew

- A screen shown at less than twice the DS's size (the top screen's small
  picture, a small column): its pixel font reads better there than letters
  drawn anew.
- Single letters, and single digits without an outline: too little to
  tell from a mark (a digit with its outline, a count, is drawn anew).
- The fonts' pictures ("KP", "PP" signs, the buttons' letters in icons).
- Text in bitmaps (a capture of the field with its panel, under a menu's
  page) and in 256-colour layers or turned sprites.
- The battles' main screen: its text reaches the screen through a capture
  shown as a bank of video memory (above), not through a layer that could
  have just its text left out. The picture is left as the DS has it there
  (the touch screen's text of a battle, the Djinn and the map, is drawn
  anew).
- Text outside the windows where its layer shows, and on an engine whose
  sprites make a window.
- Text at the widescreen's sides that the game does not place on the
  screen.

## Looking into it

With the environment variable `SD_HDTEXT_LOG` set, the log has a line for
each engine every 20 frames: how many texts were drawn and why others were
not, the pixels left out, each layer's state, and the texts with their
colours.

## Still to find out

- Shops (lists, prices, descriptions): which of their text is in sprites
  and whether all of it reads (not reached in the tests).
- The battles' text: drawn anew it would need the capture shown in display
  mode 2 made without the text's pixels, or the text found in the bank it
  shows.
- The cost with many changing numbers (a battle's HP counting down): a
  layer is read anew each frame it changes, a few milliseconds.
