# Messen

Jede Zahl auf diesen Seiten stammt aus einem der folgenden Wege. Eine Änderung gilt nur dann als Verbesserung, wenn sie
vorher und nachher auf dieselbe Weise auf demselben Rechner gemessen wurde.

## Taktgenaue Emulation

Echte Hardware hat das letzte Wort, aber für schnelles Ausprobieren ist sie zu langsam. Die meisten Messungen entstanden
in FS-UAE unter Linux mit einem **taktgenauen** 68030 mit 25 MHz (A3000 oder A4000). Zwei Dinge sind bei FS-UAE
wichtig:

- Eine CPU-Frequenz (`uae_cpu_frequency`) wird nur im taktgenauen Modus beachtet. Sonst läuft die CPU „ungefähr echt
  schnell“, und Zeiten sagen wenig.
- Der taktgenaue Modus wird stillschweigend abgeschaltet, wenn die MMU des 68030 nachgebildet wird. Die Testrechner
  haben deshalb keine MMU.

Mit diesen Einstellungen lieferte ein kleiner Test realistische A3000-Werte: `add.l` 11 Millionen pro Sekunde, Lesen aus
Fast-RAM 15,7 MB/s, Chip-RAM 6,6 MB/s. Für 68040 und 68060 hat FS-UAE keine genauen Zeiten (keine Caches, keine
Pipelines). Ergebnisse für diese CPUs kommen deshalb von echter Hardware: einem A2000 mit 68060 und 50 MHz.

**Wo der Chip-Bus zählt, sind sich die Emulatoren uneinig.** `WriteChunkyPixels` brauchte pro Feld (in ganzen Zeilen)
150 µs in WinUAE auf einem A3000 mit seinem 32-Bit-Chip-Bus, 757 µs in FS-UAE auf einem A4000 und 639 µs auf einem echten
A500 mit 68030 und 40 MHz. Jeder hat einen anderen Rechner nachgebildet, und Zeiten, die vom Chip-Bus oder den Caches des
68020/030 abhängen, können zwischen Emulatoren stark abweichen. Die endgültigen Zahlen in [chipset.md](chipset.md) kommen
von echter Hardware.

[`tools/bench/fsuae_run.sh`](../../tools/bench/fsuae_run.sh) startet eine Kopie einer AmigaOS-3.2-Systemplatte in
FS-UAE, legt den Spielordner des letzten Builds als Laufwerk `MTest:` an, führt AmigaDOS-Befehle aus und wartet, bis sie
fertig sind:

```bash
tools/bench/fsuae_run.sh a4000 'micropolis cities/haight.cty debug size=640x480 quit=20
copy micropolis.log MTest:r/haight.log'
```

Rechner: `a3000` (68030, ECS, Picasso IV), `a4000` (68030, AGA), `a1200` (68020 mit 14 MHz, AGA), `a3000-060` (68060,
nicht taktgenau). Die Ergebnisse landen in `out/fsuae/mt/r/`. Das Skript schreibt nie auf das ursprüngliche Plattenabbild.

## Zeitmessung im Programm

Zeiten werden mit `ReadEClock()` des timer.device genommen (etwa 709 kHz auf einem PAL-Rechner). `gettimeofday()` der
C-Bibliothek ist auf manchen Systemen für Schritte von wenigen Millisekunden zu grob.

## Das `DEBUG`-Log

Mit dem Tooltype `DEBUG` (oder dem Argument `debug`) schreibt das Spiel `micropolis.log` neben das Programm. Die für das
Tempo wichtigen Zeilen:

| Zeile | Bedeutung |
|---|---|
| `perf: 200 frames, render R us/frame, T tiles/frame, K KB blit/frame; S sim steps, U us/step` | alle 200 Bilder: Zeit zum Malen der geänderten Kacheln in den Bildpuffer und Simulationszeit |
| `perf: blit=... present P us/frame, B blits/frame (A atlas), ...` | Zeit zum Übertragen der Änderungen auf den Bildschirm, Zahl der Blits, wie viele Kacheln Karte oder Blitter selbst kopiert haben |
| `perf: N s: F frames/s, L loops/s, ...` | Bilder und Durchläufe der Hauptschleife pro Sekunde |
| `long step: M ms, phase P, cycle C` | ein einzelner Simulationsschritt über 80 ms, und welche der 16 Phasen es war |
| `blit auto: atlas X us/cell, wpa Y us/cell: using ...` | das Ergebnis der Zeichen-Kalibrierung (siehe [rtg.md](rtg.md)) |
| `blit: chipset auto, merge 0, c2p 16 pixels` | wie das Bild auf den Bildschirm kommt (siehe [chipset.md](chipset.md)) |

## Testoptionen

Das Spiel nimmt Testoptionen auf der Kommandozeile, nach der Stadt und `debug`:

```bash
micropolis cities/haight.cty debug size=640x480 speed=3 quit=30 scroll=20 scrollcheck
```

| Option | Wirkung |
|---|---|
| `size=WxH`, `depth=N` | Bildschirmgröße und -tiefe ohne Modus-Requester (`depth=4` oder `8` ergibt einen Chipsatz-Bildschirm) |
| `blit=auto\|atlas\|wpa\|p96\|chunky\|wcp`, `c2p=16\|32`, `merge=N` | wie das Bild auf den Bildschirm kommt, wie die Tooltypes |
| `speed=0..4` | Pause, Schildkröte, langsam, mittel, schnell |
| `quit=N` | nach etwa N Sekunden beenden (prüft dabei auch das saubere Beenden) |
| `scroll=N` | N Kacheln nach rechts und unten scrollen, Zeit pro Schritt ins Log schreiben (Blit, Pufferkopie, ganzes Bild) |
| `scrollback` | der Scroll-Test geht nach links und oben |
| `scrollcheck` | nach dem Scroll-Test den Bildschirm zurücklesen, alles neu zeichnen und Pixel für Pixel vergleichen; auf Chipsatz-Bildschirmen zusätzlich den Bildschirm mit dem Bildpuffer vergleichen |
| `dump=PFAD` | beim Beenden Bildpuffer, Fensterpuffer und Palette schreiben |
| `load=SEKUNDEN,DATEI` | nach so vielen Sekunden eine Stadt laden, ohne Dateirequester |
| `vblwait` | nach jedem Durchlauf auf den vertikalen Strahlrücklauf warten, wie bis 0.8.19 |

## Ist eine Änderung bitgleich?

Die Simulation setzt ihren Zufallsgenerator beim Laden einer Stadt nach der Uhr, deshalb unterscheiden sich zwei Läufe
normalerweise. Für Tests nehmen das Amiga-Programm `headless` und der PC-Build `headless_native` eine feste Uhrzeit und
einen festen Startwert:

```bash
headless cities/kobe.cty 480 hash 777 quiet       # auf dem Amiga: 480 Schritte (10 Spieljahre), mit Zeitmessung
```

Nach jedem Schritt geben sie Prüfsummen (Hashes) aller Tabellen der Simulation aus: Karte, Strom, Bevölkerungsdichte,
Verkehr, Verschmutzung, Kriminalität, Bodenwert, Verlauf, Geld (siehe
[`tools/native/statehash.h`](../../tools/native/statehash.h)). Amiga-Build und PC-Build liefern identische Hashes.

[`tools/bench/core_compare.sh`](../../tools/bench/core_compare.sh) baut den Kern zweimal für den PC, aus einer
Git-Version und aus dem Arbeitsstand, und vergleicht jede Stadt mit mehreren Startwerten:

```bash
tools/bench/core_compare.sh v0.8.20 480        # 25 Städte x 6 Startwerte x 10 Spieljahre
tools/bench/core_compare.sh v0.8.18 48 777     # gegen eine ältere Version
```

Beim zweiten Aufruf sieht die Ausgabe so aus (0.8.19 hat die Verkehrsdichte korrigiert, deshalb weicht zuerst die
Verkehrstabelle `trf` ab):

```
DIFFERENT: yokohama.cty seed 777, first at step S000: trf
v0.8.18 against the working tree, 48 steps: 0 runs identical, 25 different
```

Ein Umbau wird nur mit „0 different“ über alle Städte, 6 Startwerte und 10 Spieljahre angenommen. Für Code, der nur in
seltenen Fällen läuft (die Stromnetz-Suche, die bei zu wenig Strom früh aufhört), kommen Zufallskarten dazu.

[`tools/test/core_parity.py`](../../tools/test/core_parity.py) vergleicht auf dieselbe Weise den Amiga-Build mit dem
PC-Build.

## Pixelprüfungen

Ein schnellerer Zeichenweg muss genau dasselbe Bild zeigen. `scrollcheck` liest den Bildschirm zurück
(`p96ReadPixelArray` unter Picasso96, `ReadPixelArray8` auf Chipsatz-Bildschirmen; `ReadPixelArray` von cybergraphics
lieferte in unserem Testaufbau nur Nullen) und vergleicht ihn mit einem vollständigen Neuzeichnen und mit dem Bildpuffer.
`c2pbench` prüft seine Umrechnung ebenfalls mit `ReadPixelArray8`.

[English version](../en/measuring.md)
