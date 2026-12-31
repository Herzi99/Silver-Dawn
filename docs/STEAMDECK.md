# Silver Dawn on the Steam Deck

[English](#english) · [Deutsch](#deutsch)

## English

Silver Dawn runs on the Steam Deck as the AppImage,
`silver-dawn-linux-x86_64.AppImage`, from the
[Releases page](https://github.com/Herzi99/Silver-Dawn/releases): the whole
Linux package in one file, with nothing to unpack or install. It works the
same with the European (BO5P) and the American (BO5E) ROM.

### First start (Desktop Mode)

The first start is easiest in Desktop Mode, where a file can be chosen and
dropped on the window.

1. Hold the power button, **Switch to Desktop**.
2. Download the AppImage and put it where it is to stay, for example in a
   folder `Games` in your home folder. Steam starts it from there, and an
   update replaces it there. Keep it on the Deck's own storage or on a card
   formatted by the Deck: on a card formatted for Windows (exFAT) a program
   may not be allowed to start.
3. In the file manager (Dolphin): right click the AppImage, **Properties**,
   **Permissions**, tick **Is executable**, **OK**.
4. Start it by a double click. The launcher shows; choose your ROM (or drop
   it on the window), then how the game is shown (full screen is suggested
   on the Deck) and the quality. The game is then set up for the Deck: this
   takes some minutes and needs the internet once, for the compiler (about
   95 MB). Python, which the setup uses, is part of SteamOS.
5. Close Silver Dawn.

### Adding it to Steam (for Game Mode)

1. Still in Desktop Mode, open Steam: **Games**, **Add a Non-Steam Game to
   My Library...**, **Browse...**, choose the AppImage (set the file type to
   *All Files* if it is not listed), **Add Selected Programs**.
2. **Return to Gaming Mode**. Silver Dawn is in the library under
   **Non-Steam**.

A picture for the library can be set in Game Mode under the game's
**Properties** (or in Desktop Mode with a right click on it, **Manage**).

### Launch options

None are needed. Set them, if ever, in the game's **Properties**,
**Launch Options**:

| Launch options | What for |
| --- | --- |
| `APPIMAGE_EXTRACT_AND_RUN=1 %command%` | The AppImage does not start and the log of Steam names FUSE: it is then unpacked to a temporary folder at each start instead (a few seconds longer). |
| `%command% --fullscreen` | Full screen at this start, whatever Settings say. |
| `%command% --windowed` | A window at this start. In Game Mode a window fills the screen too. |

### Controls

The Deck's own controls work as a controller; no layout of Steam's is
needed. The buttons are shown as printed on the Deck (A, B, X, Y, L1, R1,
L4, R4...) in the launcher and in Settings, Controls.

- The game's buttons are by their **place**, as on the DS: the DS's A is
  the right button (**B** on the Deck), the DS's B the bottom one (**A**),
  X the top one (**Y**), Y the left one (**X**). L1 and R1 are L and R,
  **Menu** is Start, **View** is Select, the d-pad and the left stick move.
  All of it can be changed in Settings, Controls.
- **R3** (pressing the right stick) shows the touch screen alone, or goes
  back.
- **L4** (the upper left back button) opens Silver Dawn's own menu
  (settings, quit, while the game runs), and closes it again. In Game Mode
  Steam keeps the Steam button, which is the Guide button that opens the
  menu on other controllers, so the Deck has L4 for it by itself: no layout
  in Steam is needed. It can be put on another button in Settings, Controls,
  **Open Silver Dawn menu**. Escape opens the menu too. (If you had set L4
  to Esc in Steam's controller settings for an older version, that still
  works, but is no longer needed.)
- The other back buttons **R4, L5, R5**, the triggers and the trackpads do
  nothing in the game until you bind them.
- The **Steam** and **...** buttons belong to Steam.
- The **touchscreen** works as the DS's touch screen, and taps in the
  launcher as clicks.

### Screen, window and Game Mode

- In Game Mode Steam shows the game on the whole screen at 1280×800 (its
  compositor, gamescope, fills the screen with the game's window). Choose
  **Full screen** on the first start, as suggested: Silver Dawn then lays
  out its screens for exactly 1280×800.
- On the Deck the recommended settings are lighter ones by themselves: 3D at
  2x, no MSAA, frame rate Original, worker threads on, full screen.
  Settings, Graphics, **Widescreen (3D)**: *16:10* or *Automatic* fill the
  Deck's screen.
- Steam's **Frame limit** in the quick access menu (**...**) can stay off,
  or at 60: Silver Dawn keeps the game at the DS's speed itself.
- The mouse pointer: the right trackpad moves it, with Steam's default
  layout for a non-Steam game.
- **Text fields** (a few in Settings): **Steam + X** opens Steam's on-screen
  keyboard.

### Saves, settings and updates

- Saves, settings, the game set up for the Deck, screenshots, videos and the
  logs are in `~/.local/share/silver-dawn` (in Dolphin: the home folder,
  show hidden files, `.local/share/silver-dawn`), never in the AppImage. They
  are kept when the AppImage is replaced or deleted. The saves are in its
  folder `saves`.
- **Update now** (or Settings, Program, **Update automatically**) downloads
  the new AppImage, checks it and puts it in place of the old one under the
  same name, so the Steam shortcut goes on starting the new version. The
  old one is kept as `<name>.old` until the new one has started, then
  removed. If the AppImage's folder cannot be written (or a release has no
  AppImage), the launcher says so and offers the release's page instead:
  download the new AppImage there and put it in place of the old one, under
  the same name.
- A problem: the launcher's **Report a problem**, with the log of the run in
  `~/.local/share/silver-dawn/logs`.

## Deutsch

Silver Dawn läuft auf dem Steam Deck als AppImage,
`silver-dawn-linux-x86_64.AppImage`, von der
[Release-Seite](https://github.com/Herzi99/Silver-Dawn/releases): das ganze
Linux-Paket in einer Datei, nichts zu entpacken oder zu installieren. Es geht
gleich mit der europäischen (BO5P) und der amerikanischen (BO5E) ROM.

### Erster Start (Desktop-Modus)

Der erste Start geht am einfachsten im Desktop-Modus, wo man eine Datei
wählen und aufs Fenster ziehen kann.

1. Ein-/Aus-Taste gedrückt halten, **Zum Desktop wechseln**.
2. Die AppImage herunterladen und dort hinlegen, wo sie bleiben soll, etwa in
   einen Ordner `Games` im Home-Ordner. Steam startet sie von dort, und ein
   Update ersetzt sie dort. Lass sie auf dem eigenen Speicher des Deck oder
   auf einer Karte, die das Deck formatiert hat: Auf einer für Windows
   formatierten Karte (exFAT) darf ein Programm unter Umständen nicht starten.
3. Im Dateimanager (Dolphin): Rechtsklick auf die AppImage,
   **Eigenschaften**, **Berechtigungen**, **Ausführbar** anhaken, **OK**.
4. Per Doppelklick starten. Der Launcher erscheint; wähle deine ROM (oder
   zieh sie aufs Fenster), dann, wie das Spiel gezeigt wird (auf dem Deck
   wird Vollbild vorgeschlagen), und die Qualität. Danach wird das Spiel für
   das Deck eingerichtet: Das dauert einige Minuten und braucht einmal
   Internet, für den Compiler (etwa 95 MB). Python, das die Einrichtung
   braucht, ist bei SteamOS dabei.
5. Silver Dawn schließen.

### Zu Steam hinzufügen (für den Spielmodus)

1. Noch im Desktop-Modus Steam öffnen: **Spiele**, **Ein Nicht-Steam-Spiel
   zu meiner Bibliothek hinzufügen...**, **Durchsuchen...**, die AppImage
   wählen (den Dateityp auf *Alle Dateien* stellen, wenn sie nicht gezeigt
   wird), **Ausgewählte Programme hinzufügen**.
2. **Zum Spielmodus zurückkehren**. Silver Dawn steht in der Bibliothek unter
   **Nicht-Steam**.

Ein Bild für die Bibliothek lässt sich im Spielmodus unter den
**Eigenschaften** des Spiels setzen (oder im Desktop-Modus per Rechtsklick
darauf, **Verwalten**).

### Startoptionen

Es braucht keine. Wenn doch, stehen sie in den **Eigenschaften** des Spiels
unter **Startoptionen**:

| Startoptionen | Wofür |
| --- | --- |
| `APPIMAGE_EXTRACT_AND_RUN=1 %command%` | Die AppImage startet nicht, und das Log von Steam nennt FUSE: Sie wird dann bei jedem Start stattdessen in einen temporären Ordner entpackt (ein paar Sekunden länger). |
| `%command% --fullscreen` | Vollbild bei diesem Start, egal was in den Einstellungen steht. |
| `%command% --windowed` | Ein Fenster bei diesem Start. Im Spielmodus füllt auch ein Fenster den Bildschirm. |

### Steuerung

Die eingebaute Steuerung des Deck geht als Controller; ein Layout von Steam
ist nicht nötig. Die Tasten werden so gezeigt, wie sie auf dem Deck stehen
(A, B, X, Y, L1, R1, L4, R4...), im Launcher und unter Einstellungen,
Steuerung.

- Die Tasten des Spiels gehen nach ihrer **Lage**, wie auf dem DS: Das A des
  DS ist die rechte Taste (**B** auf dem Deck), das B des DS die untere
  (**A**), X die obere (**Y**), Y die linke (**X**). L1 und R1 sind L und R,
  **Menü** ist Start, **Ansicht** ist Select, Steuerkreuz und linker Stick
  bewegen. Alles lässt sich unter Einstellungen, Steuerung ändern.
- **R3** (rechten Stick drücken) zeigt den Touchscreen allein oder geht
  zurück.
- **L4** (die obere linke Rücktaste) öffnet das eigene Menü von Silver Dawn
  (Einstellungen, Beenden, während das Spiel läuft) und schließt es wieder.
  Im Spielmodus behält Steam die Steam-Taste für sich, und die ist die
  Guide-Taste, die auf anderen Controllern das Menü öffnet; darum hat das
  Deck von selbst L4 dafür: Ein Layout in Steam ist nicht nötig. Unter
  Einstellungen, Steuerung, **Silver-Dawn-Menü öffnen** lässt es sich auf eine
  andere Taste legen. Auch Escape öffnet das Menü. (Wer für eine ältere
  Version L4 in den Controller-Einstellungen von Steam auf Esc gelegt hat:
  Das geht weiter, ist aber nicht mehr nötig.)
- Die anderen hinteren Tasten **R4, L5, R5**, die Trigger und die Trackpads
  tun im Spiel nichts, bis du sie belegst.
- Die Tasten **Steam** und **...** gehören Steam.
- Der **Touchscreen** ist der Touchscreen des DS, und im Launcher ist ein
  Tippen ein Klick.

### Bildschirm, Fenster und Spielmodus

- Im Spielmodus zeigt Steam das Spiel auf dem ganzen Bildschirm in 1280×800
  (sein Compositor, gamescope, füllt den Bildschirm mit dem Fenster des
  Spiels). Wähle beim ersten Start **Vollbild**, wie vorgeschlagen: Dann
  ordnet Silver Dawn seine Bildschirme genau für 1280×800 an.
- Auf dem Deck sind die empfohlenen Einstellungen von selbst leichter: 3D in
  2x, kein MSAA, Bildrate Original, Rechenstränge an, Vollbild.
  Einstellungen, Grafik, **Breitbild (3D)**: *16:10* oder *Automatisch*
  füllen den Bildschirm des Deck.
- Die **Bildratenbegrenzung** von Steam im Schnellzugriffsmenü (**...**) kann
  aus bleiben oder auf 60 stehen: Silver Dawn hält das Spiel selbst im Tempo
  des DS.
- Der Mauszeiger: Das rechte Trackpad bewegt ihn, mit dem Standard-Layout
  von Steam für ein Nicht-Steam-Spiel.
- **Textfelder** (ein paar in den Einstellungen): **Steam + X** öffnet die
  Bildschirmtastatur von Steam.

### Spielstände, Einstellungen und Updates

- Spielstände, Einstellungen, das für das Deck eingerichtete Spiel,
  Bildschirmfotos, Videos und die Logs liegen in
  `~/.local/share/silver-dawn` (in Dolphin: Home-Ordner, versteckte Dateien
  zeigen, `.local/share/silver-dawn`), nie in der AppImage. Sie bleiben, wenn
  die AppImage ersetzt oder gelöscht wird. Die Spielstände sind dort im
  Ordner `saves`.
- **Jetzt aktualisieren** (oder Einstellungen, Programm, **Automatisch
  aktualisieren**) lädt die neue AppImage, prüft sie und setzt sie unter
  demselben Namen an die Stelle der alten, so dass die Verknüpfung in Steam
  weiter die neue Version startet. Die alte bleibt als `<Name>.old`, bis die
  neue gestartet ist, und wird dann entfernt. Lässt sich der Ordner der
  AppImage nicht beschreiben (oder hat ein Release keine AppImage), sagt der
  Launcher das und bietet stattdessen die Seite des Releases an: Lade dort
  die neue AppImage und lege sie unter demselben Namen an die Stelle der
  alten.
- Ein Problem: **Problem melden** im Launcher, mit dem Log des Laufs in
  `~/.local/share/silver-dawn/logs`.
