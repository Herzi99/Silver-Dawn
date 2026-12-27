<!-- Was in der kommenden Version neu ist, für Spieler: zeigt der Launcher
nach dem Update (tools/release/whats_new.py). Eine "- "-Zeile je Änderung, unter ihrer Gruppe. -->

## Besser

- Die 3D-Auflösung bleibt auf Passend zum Fenster (Voreinstellung), wenn Senken nicht wirklich hilft: Läuft das Spiel zu langsam, senkt Silver Dawn sie eine Stufe und nimmt diese Stufe jetzt zurück, wenn das Spiel dadurch nicht schneller wird. Hatte Silver Dawn sie bei dir gesenkt (etwa auf 2x), steht sie einmalig wieder auf Passend zum Fenster; einen Wert, den du selbst gewählt hast, behält sie.
- Die Musik hält ihr Tempo besser: Reißt der Ton ab, weil Bilder zu spät kommen, hält Silver Dawn etwas mehr Ton bereit, damit es nicht wieder passiert.
- Das Protokoll sagt jetzt für jede Minute, wie schnell der Ton des Spiels lief und wie oft er abriss, damit sich eine Meldung zur Musik prüfen lässt.

## Behoben

- Vollbild beim ersten Start: Das Bild füllt den Bildschirm jetzt sofort; Vollbild aus- und wieder einschalten (F11) ist nicht mehr nötig.
- Mods: Silver Dawn führt den geänderten Code eines Mods jetzt immer aus. Vorher lief bei manchen Mod-Änderungen noch der Code des Originalspiels, was etwa bei eigenen Bossen, sprechenden Porträts oder neuen Psynergien zum Absturz führen konnte.
