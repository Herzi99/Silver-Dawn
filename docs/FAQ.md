# Questions players ask

*Die deutsche Fassung steht [weiter unten](#deutsch).*

- [Which ROM do I need, and where does it go?](#which-rom-do-i-need-and-where-does-it-go)
- [Can I get the ROM from you?](#can-i-get-the-rom-from-you)
- [Android, phones, DraStic?](#android-phones-drastic)
- [Steam Deck, ROG Ally and other handhelds](#steam-deck-rog-ally-and-other-handhelds)
- [The music sounds stretched or slow](#the-music-sounds-stretched-or-slow)
- [Full screen, window, screen layouts, widescreen](#full-screen-window-screen-layouts-widescreen)
- [How do I add a mod?](#how-do-i-add-a-mod)
- [Where are my saves?](#where-are-my-saves)
- [How do I update?](#how-do-i-update)
- [Something went wrong: how do I report it?](#something-went-wrong-how-do-i-report-it)

## Which ROM do I need, and where does it go?

A ROM of *Golden Sun: Dark Dawn* for the Nintendo DS, dumped from your own
cartridge:

- the European release (game code **BO5P**), or
- the American release (game code **BO5E**).

Both get every feature and every update. The only difference is the one the
ROM brings: the American release has English game text only, the European
one English, German, French, Italian and Spanish. With the Japanese release
(BO5J), or a later version of a cartridge, Silver Dawn's own features stay
off.

Start `silver-dawn.exe` (on Linux `silver-dawn`) and drop the ROM on its
window, or choose it in the setup. The ROM can be anywhere: Silver Dawn
remembers where it is and does not change it, so keep it in a folder where it
stays (for example a `ROMs` folder next to Silver Dawn). The first time, the
game is built from it for your computer (some minutes; about 2 GB of free
space is needed while it runs). After that, **Play**.

## Can I get the ROM from you?

No. Silver Dawn contains no part of the game, and no ROMs or game files are
provided, here or on Discord. Please do not ask for them, and do not post
links to them.

## Android, phones, DraStic?

Silver Dawn runs on PCs only: Windows and Linux, 64-bit. There is no Android,
iPhone or Mac version.

To play **mods** on a phone or in a DS emulator (DraStic, melonDS, DeSmuME,
NooDS), use **Silver Dusk**, the mod builder that comes with Silver Dawn. In
its Project tab, **Target** ("Zielsystem") offers **For emulators / phone**
or **Both**. That build stays within a real DS's limits and writes
`SilverDusk_EU_Emulator.xdelta` (or `SilverDusk_US_Emulator…` for the US
ROM). Apply it to your own unchanged ROM of the same release with a patching
tool (Rom Patcher JS works on a phone too) and play the patched ROM in the
emulator. Details:
[Silver Dusk, mods for emulators and phones](https://github.com/Herzi99/SilverDusk/blob/main/docs/EMULATOREN.md).

Silver Dawn's own features (quick heal, the Psynergy wheel, the party walking
behind, the trackers, widescreen and the others) are part of the PC program
and are not in such a build.

## Steam Deck, ROG Ally and other handhelds

Silver Dawn runs on handhelds with Windows (such as the ROG Ally). The
Steam Deck runs Linux: take the AppImage, `silver-dawn-linux-x86_64.AppImage`,
from the [Releases page](https://github.com/Herzi99/Silver-Dawn/releases).
It is the whole Linux package in one file, with nothing to unpack or set up.

**Steam Deck, Game Mode:** the AppImage is added to Steam as a non-Steam game
once, in the Desktop Mode:

1. Hold the power button, **Switch to Desktop**.
2. Download the AppImage (for example into *Downloads*) and keep it where it
   is to stay: Steam starts it from there. In the file manager (Dolphin):
   right click, **Properties**, **Permissions**, tick **Is executable**.
3. Start it once by a double click: choose your ROM and let the game be set
   up (this needs the internet once, for the compiler).
4. In Steam (Desktop Mode): **Games**, **Add a Non-Steam Game to My
   Library**, **Browse**, choose the AppImage (set the file type to *All
   Files* if it is not listed), **Add Selected Programs**.
5. **Return to Gaming Mode**: Silver Dawn is in the library under
   *Non-Steam*. The Deck's buttons work as on the DS, by their position.

Saves, settings and the game set up stay in `~/.local/share/silver-dawn`,
never in the AppImage, so they are kept when the AppImage is replaced.
**Update now** replaces the AppImage under its own name, so the Steam
shortcut goes on working. If the AppImage does not start with a FUSE error,
start it with `--appimage-extract-and-run`. All of it, with the launch
options, the controls and Game Mode: [Silver Dawn on the Steam Deck](STEAMDECK.md).

For a steady 60 frames a second:

- Settings, Picture, **Recommended settings** first: they suit the display
  and the graphics.
- Settings, Graphics, **3D resolution**: *To fit the window* (the default)
  is fine on most handhelds. If the game is too slow, choose a lower value
  (2x or 3x).
- Settings, Graphics, **Frame rate**: *60* or *Original*. Higher rates
  draw more 3D pictures a second and cost more.
- Settings, Graphics, **Anti-aliasing**: *Off* or *MSAA 2x*.
- Settings, Graphics, **Widescreen (3D)**: *16:10* fits the Steam Deck's
  screen; *Automatic* fills any screen.
- Settings, Advanced, **Worker threads**: leave on *Auto*.
- Plug the handheld in, or use its performance mode: on battery many of them
  run slower.

## The music sounds stretched or slow

When the PC cannot keep up with the game for a while, Silver Dawn makes the
sound longer at its own pitch rather than letting it play lower or crackle.
If the music sounds stretched, the game is running slower than the DS: use
the settings above (a lower 3D resolution, frame rate 60, anti-aliasing off),
and close programs that use much of the processor. If it keeps happening,
report it with the log: the log says how fast the sound played each minute.

## Full screen, window, screen layouts, widescreen

- **F11** (or Alt+Enter) switches between full screen and a window.
- **Tab** switches the two screens between side by side and stacked.
- **F12** switches between whole-number scaling and filling the window.
- **F10** changes the top screen's picture.
- **F9** shows the touch screen alone, or goes back. **F4** keeps a screenshot.
- **F8** records a video of the window with the game's sound; F8 again saves
  it (a WebM file in the `videos` folder of the user data folder, which
  Discord and browsers play). Settings, Videos sets its quality and its
  longest length (5 minutes unless changed).
- These keys can be changed in Settings, Controls.

Settings, Picture, **The two screens** chooses the layout: a large touch
screen with the top screen small, or with the top screen in a column at the
left (the side column, the default on wide screens), one above the other
(touch screen larger, or both the same), side by side, or the bottom screen
only.

Settings, Graphics, **Widescreen (3D)**: *Automatic* (default) makes the
3D scene as wide as the window lets it be, up to 21:9, without black bars;
also *16:9*, *16:10*, *21:9* or *Off*. **Widescreen HUD** puts the game's
icons and boxes at the wide edges (*Wide*) or leaves them in the middle
(*Centred*).

## How do I add a mod?

Mods come as a patch (`.xdelta`) or a mod package (`.sdmod`). Drop it on the
Silver Dawn window after your ROM, or use **Add a mod (patch)** on the Play
or Mods page. Silver Dawn applies it itself (no patching tool needed), checks
it and plays it. Your ROM stays unchanged; the patched ROM is
written next to it.

- Every mod has its own save, so nothing mixes; the first time a mod is
  played since this was so, its save starts as a copy of the one it shared
  with the original, which stays as it is. A mod plays with the original's
  built game, once that is set up (what the mod changed runs interpreted),
  with nothing to build;
  **Translate the mod fully (faster)** builds one of its own. **My games** on
  the Mods page switches between the original and your mods.
- A mod package holds a patch for each release: Silver Dawn takes the one for
  your ROM, and says so when the mod has none for it.
- Mods with an update source show an update on the Mods page; one click
  brings it in, and the mod's save is backed up first.
- To make your own mod, the Mods page opens your ROM in Silver Dusk.

## Where are my saves?

In the `saves` folder of Silver Dawn's user data folder:

- Windows: `%LOCALAPPDATA%\SilverDawn\saves` (paste it into Explorer's
  address bar)
- Linux: `~/.local/share/silver-dawn/saves`
- If a file `portable.txt` lies next to `silver-dawn.exe`: the folder
  `user data\saves` next to it.

The game's save is `BO5P.sav` (European ROM) or `BO5E-9bcb2552.sav`
(American); a mod's has the mod's code after the name (`BO5P-<code>.sav`), or,
for a mod that changes only data, `-mod-` and an id of its own
(`BO5P-mod-<id>.sav`). Each run keeps the save as it was before in
`.sav.backup`, and each update first copies all saves (with the enemies fought
and the training ground's records beside them) into a folder
`update-from-<version>`, named after the version updated from; the last 10
such folders are kept.

The file is the cartridge's 256 KiB save as many emulators keep it. To bring
a save from an emulator, close Silver Dawn, keep a copy of the old file, and
put the emulator's `.sav` of the same release there under that name.

## How do I update?

The launcher asks GitHub for a newer version at each start. When there is
one, the card under the pages says so: **Update now** downloads it, puts it
in place and starts it. Your saves (backed up first), settings and mods stay,
and a **What's new** page shows what changed. Settings, Program, **Update
automatically** does this by itself. You can also download the newest
package from the [Releases page](https://github.com/Herzi99/Silver-Dawn/releases)
and unpack it over the old one.
The AppImage is updated the same way: the new one takes the place of the
old file, under its name.

## Something went wrong: how do I report it?

Every run writes a log. **Report a problem**, on the launcher's Help & Info
page or in the pause menu (Escape), opens the
[report form](https://github.com/Herzi99/Silver-Dawn/issues/new/choose) on
GitHub with your version and system filled in, and opens the folder of the
logs (`logs` in the user data folder, see above). Attach the log of the run
where it happened, and say what you did just before. Never attach the ROM,
saves or other game files.

---

## Deutsch

- [Welche ROM brauche ich, und wohin damit?](#welche-rom-brauche-ich-und-wohin-damit)
- [Bekomme ich die ROM von euch?](#bekomme-ich-die-rom-von-euch)
- [Android, Handy, DraStic?](#android-handy-drastic)
- [Steam Deck, ROG Ally und andere Handhelds](#steam-deck-rog-ally-und-andere-handhelds)
- [Die Musik klingt gedehnt oder langsam](#die-musik-klingt-gedehnt-oder-langsam)
- [Vollbild, Fenster, Bildschirmanordnung, Breitbild](#vollbild-fenster-bildschirmanordnung-breitbild)
- [Wie füge ich eine Mod hinzu?](#wie-füge-ich-eine-mod-hinzu)
- [Wo sind meine Spielstände?](#wo-sind-meine-spielstände)
- [Wie aktualisiere ich?](#wie-aktualisiere-ich)
- [Etwas ist schiefgegangen: wie melde ich es?](#etwas-ist-schiefgegangen-wie-melde-ich-es)

### Welche ROM brauche ich, und wohin damit?

Eine ROM von *Golden Sun: Dark Dawn* für den Nintendo DS, von deinem eigenen
Modul ausgelesen:

- die europäische Fassung (Spielcode **BO5P**) oder
- die amerikanische Fassung (Spielcode **BO5E**).

Beide bekommen jede Funktion und jedes Update. Der einzige Unterschied ist
der, den die ROM mitbringt: Die amerikanische Fassung hat nur englischen
Spieltext, die europäische Englisch, Deutsch, Französisch, Italienisch und
Spanisch. Mit der japanischen Fassung (BO5J) oder einer späteren Version
eines Moduls bleiben die eigenen Funktionen von Silver Dawn aus.

`silver-dawn.exe` starten (unter Linux `silver-dawn`) und die ROM ins Fenster
ziehen oder bei der Einrichtung auswählen. Die ROM kann überall liegen: Silver
Dawn merkt sich, wo sie liegt, und ändert sie nicht; leg sie also in einen
Ordner, in dem sie bleibt (zum Beispiel einen Ordner `ROMs` neben Silver
Dawn). Beim ersten Mal wird das Spiel daraus für deinen Computer gebaut (ein
paar Minuten; währenddessen werden etwa 2 GB freier Platz gebraucht). Danach
**Spielen**.

### Bekomme ich die ROM von euch?

Nein. Silver Dawn enthält keinen Teil des Spiels, und es gibt keine ROMs oder
Spieldateien, weder hier noch auf Discord. Bitte frag nicht danach und poste
keine Links darauf.

### Android, Handy, DraStic?

Silver Dawn läuft nur auf PCs: Windows und Linux, 64 Bit. Es gibt keine
Fassung für Android, iPhone oder Mac.

Um **Mods** auf dem Handy oder in einem DS-Emulator (DraStic, melonDS,
DeSmuME, NooDS) zu spielen, nimm **Silver Dusk**, den Mod-Baukasten, der bei
Silver Dawn dabei ist. Im Reiter Projekt bietet **Zielsystem** die Wahl
**Für Emulatoren / Handy** oder **Beide**. Dieser Bau bleibt in den Grenzen
eines echten DS und schreibt `SilverDusk_EU_Emulator.xdelta` (oder
`SilverDusk_US_Emulator…` für die US-ROM). Wende ihn mit einem Patch-Programm
auf deine eigene, unveränderte ROM derselben Fassung an (Rom Patcher JS geht
auch auf dem Handy) und spiel die gepatchte ROM im Emulator. Mehr dazu:
[Silver Dusk, Mods für Emulatoren und Handys](https://github.com/Herzi99/SilverDusk/blob/main/docs/EMULATOREN.md).

Die eigenen Funktionen von Silver Dawn (Schnellheilung, Psynergy-Rad, die
Gruppe läuft mit, die Tracker, Breitbild und die anderen) gehören zum
PC-Programm und sind in so einem Bau nicht dabei.

### Steam Deck, ROG Ally und andere Handhelds

Silver Dawn läuft auf Handhelds mit Windows (etwa dem ROG Ally). Das
Steam Deck läuft mit Linux: Nimm die AppImage,
`silver-dawn-linux-x86_64.AppImage`, von der
[Release-Seite](https://github.com/Herzi99/Silver-Dawn/releases). Sie ist das
ganze Linux-Paket in einer Datei, nichts zu entpacken oder einzurichten.

**Steam Deck, Spielmodus:** Die AppImage wird einmal im Desktop-Modus als
Nicht-Steam-Spiel zu Steam hinzugefügt:

1. Ein-/Aus-Taste gedrückt halten, **Zum Desktop wechseln**.
2. Die AppImage herunterladen (etwa nach *Downloads*) und dort lassen, wo sie
   bleiben soll: Steam startet sie von dort. Im Dateimanager (Dolphin):
   Rechtsklick, **Eigenschaften**, **Berechtigungen**, **Ausführbar** anhaken.
3. Einmal per Doppelklick starten: die ROM wählen und das Spiel einrichten
   lassen (dafür braucht es einmal Internet, für den Compiler).
4. In Steam (Desktop-Modus): **Spiele**, **Ein Nicht-Steam-Spiel zu meiner
   Bibliothek hinzufügen**, **Durchsuchen**, die AppImage wählen (den
   Dateityp auf *Alle Dateien* stellen, wenn sie nicht gezeigt wird),
   **Ausgewählte Programme hinzufügen**.
5. **Zum Spielmodus zurückkehren**: Silver Dawn steht in der Bibliothek unter
   *Nicht-Steam*. Die Tasten des Deck gehen wie auf dem DS, nach ihrer Lage.

Spielstände, Einstellungen und das eingerichtete Spiel bleiben in
`~/.local/share/silver-dawn`, nie in der AppImage, und bleiben also, wenn die
AppImage ersetzt wird. **Jetzt aktualisieren** ersetzt die AppImage unter
ihrem eigenen Namen, so dass die Verknüpfung in Steam weiter geht. Startet die
AppImage mit einem FUSE-Fehler nicht, starte sie mit
`--appimage-extract-and-run`. Alles dazu, mit Startoptionen, Steuerung und
Spielmodus: [Silver Dawn auf dem Steam Deck](STEAMDECK.md#deutsch).

Für gleichmäßige 60 Bilder pro Sekunde:

- Zuerst Einstellungen, Bild, **Empfohlene Einstellungen**: Sie passen zu
  Bildschirm und Grafik.
- Einstellungen, Grafik, **3D-Auflösung**: *Passend zum Fenster* (die
  Voreinstellung) passt auf den meisten Handhelds. Ist das Spiel zu langsam,
  einen kleineren Wert wählen (2x oder 3x).
- Einstellungen, Grafik, **Bildrate**: *60* oder *Original*. Höhere Raten
  zeichnen mehr 3D-Bilder pro Sekunde und kosten mehr.
- Einstellungen, Grafik, **Kantenglättung**: *Aus* oder *MSAA 2x*.
- Einstellungen, Grafik, **Breitbild (3D)**: *16:10* passt zum Bildschirm des
  Steam Deck; *Automatisch* füllt jeden Bildschirm.
- Einstellungen, Erweitert, **Rechenstränge**: auf *Auto* lassen.
- Das Handheld ans Netzteil hängen oder seinen Leistungsmodus nutzen: Im
  Akkubetrieb laufen viele langsamer.

### Die Musik klingt gedehnt oder langsam

Kommt der PC eine Weile nicht mit dem Spiel mit, macht Silver Dawn den Ton in
seiner eigenen Tonhöhe länger, statt ihn tiefer oder knackend zu spielen.
Klingt die Musik gedehnt, läuft das Spiel langsamer als der DS: Nimm die
Einstellungen oben (kleinere 3D-Auflösung, Bildrate 60, Kantenglättung aus)
und schließ Programme, die viel Prozessor brauchen. Passiert es weiter, melde
es mit dem Log: Das Log sagt, wie schnell der Ton in jeder Minute lief.

### Vollbild, Fenster, Bildschirmanordnung, Breitbild

- **F11** (oder Alt+Enter) wechselt zwischen Vollbild und Fenster.
- **Tab** wechselt die zwei Bildschirme zwischen nebeneinander und
  übereinander.
- **F12** wechselt zwischen ganzzahliger Skalierung und fensterfüllend.
- **F10** ändert das Bild des oberen Bildschirms.
- **F9** zeigt nur den Touchscreen oder geht zurück. **F4** macht ein Bildschirmfoto.
- **F8** nimmt ein Video des Fensters mit dem Ton des Spiels auf; F8 noch
  einmal speichert es (eine WebM-Datei im Ordner `videos` des
  Benutzerdatenordners, die Discord und Browser abspielen). Einstellungen,
  Videos legt die Qualität und die Höchstlänge fest (5 Minuten, wenn nicht
  geändert).
- Diese Tasten lassen sich unter Einstellungen, Steuerung ändern.

Einstellungen, Bild, **Die zwei Bildschirme** wählt die Anordnung: großer
Touchscreen mit kleinem oberem Bildschirm oder mit dem oberen Bildschirm in
einer Spalte links (die Seitenspalte, auf breiten Bildschirmen die
Voreinstellung), übereinander (Touchscreen größer oder beide gleich),
nebeneinander oder nur der untere Bildschirm.

Einstellungen, Grafik, **Breitbild (3D)**: *Automatisch* (Voreinstellung)
macht die 3D-Szene so breit, wie das Fenster es zulässt, bis 21:9, ohne
schwarze Balken; dazu *16:9*, *16:10*, *21:9* oder *Aus*. Die
**Breitbild-Anzeige** setzt die Symbole und Kästen des Spiels an die breiten
Ränder (*Breit*) oder lässt sie in der Mitte (*Mittig*).

### Wie füge ich eine Mod hinzu?

Mods kommen als Patch (`.xdelta`) oder als Mod-Paket (`.sdmod`). Zieh sie
nach deiner ROM ins Fenster von Silver Dawn, oder nimm **Mod (Patch)
hinzufügen** auf der Seite Spielen oder Mods. Silver Dawn wendet sie selbst an
(kein Patch-Programm nötig), prüft sie und startet sie. Deine ROM
bleibt unverändert; die gepatchte ROM wird daneben geschrieben.

- Jede Mod hat ihren eigenen Spielstand, nichts vermischt sich; beim ersten
  Spielen, seit das so ist, beginnt ihr Spielstand als Kopie dessen, den sie
  bisher mit dem Original geteilt hat, und der des Originals bleibt, wie er ist.
  Eine Mod spielt mit dem gebauten Spiel des Originals, sobald das eingerichtet
  ist (was die Mod geändert hat, läuft interpretiert), ohne eigenen Bau;
  **Mod ganz übersetzen (schneller)** baut ihr ein eigenes. **Meine Spiele**
  auf der Seite Mods wechselt zwischen dem Original und deinen Mods.
- Ein Mod-Paket enthält einen Patch für jede Fassung: Silver Dawn nimmt den
  für deine ROM und sagt es, wenn die Mod keinen dafür hat.
- Mods mit Update-Quelle zeigen ein Update auf der Seite Mods; ein Klick holt
  es, der Spielstand der Mod wird vorher gesichert.
- Eine eigene Mod bauen: Die Seite Mods öffnet deine ROM in Silver Dusk.

### Wo sind meine Spielstände?

Im Ordner `saves` im Benutzerdatenordner von Silver Dawn:

- Windows: `%LOCALAPPDATA%\SilverDawn\saves` (in die Adresszeile des
  Explorers einfügen)
- Linux: `~/.local/share/silver-dawn/saves`
- Liegt eine Datei `portable.txt` neben `silver-dawn.exe`: der Ordner
  `user data\saves` daneben.

Der Spielstand heißt `BO5P.sav` (europäische ROM) oder `BO5E-9bcb2552.sav`
(amerikanische); der einer Mod hat den Code der Mod hinter dem Namen
(`BO5P-<Code>.sav`), bei einer Mod, die nur Daten ändert, `-mod-` und eine
eigene Kennung (`BO5P-mod-<Kennung>.sav`). Jeder Lauf behält den Spielstand von
vorher als `.sav.backup`, und jedes Update kopiert zuerst alle Spielstände (mit
den bekämpften Gegnern und den Rekorden des Trainingsplatzes daneben) in einen
Ordner `update-from-<Version>`, benannt nach der Version, von der aus
aktualisiert wird; die letzten 10 dieser Ordner bleiben.

Die Datei ist der 256-KiB-Spielstand des Moduls, so wie viele Emulatoren ihn
speichern. Einen Spielstand aus einem Emulator übernehmen: Silver Dawn
schließen, eine Kopie der alten Datei behalten und die `.sav` des Emulators
derselben Fassung unter diesem Namen dort hineinlegen.

### Wie aktualisiere ich?

Der Launcher fragt bei jedem Start auf GitHub nach einer neueren Version.
Gibt es eine, sagt es die Karte unter den Seiten: **Jetzt aktualisieren** lädt
sie, setzt sie ein und startet sie. Deine Spielstände (vorher gesichert),
Einstellungen und Mods bleiben, und die Seite **Neu in dieser Version** zeigt,
was sich geändert hat. Einstellungen, Programm, **Automatisch aktualisieren**
macht das von selbst. Du kannst auch das neueste Paket von der
[Release-Seite](https://github.com/Herzi99/Silver-Dawn/releases) laden und
über das alte entpacken.
Die AppImage wird genauso aktualisiert: Die neue tritt an die Stelle der
alten Datei, unter ihrem Namen.

### Etwas ist schiefgegangen: wie melde ich es?

Jeder Lauf schreibt ein Log. **Problem melden**, auf der Seite Hilfe & Info
des Launchers oder im Pausenmenü (Escape), öffnet das
[Meldeformular](https://github.com/Herzi99/Silver-Dawn/issues/new/choose) auf
GitHub, ausgefüllt mit deiner Version und deinem System, und öffnet den
Ordner mit den Logs (`logs` im Benutzerdatenordner, siehe oben). Häng das Log
des Laufs an, in dem es passiert ist, und schreib, was du kurz davor gemacht
hast. Häng nie die ROM, Spielstände oder andere Spieldateien an.
