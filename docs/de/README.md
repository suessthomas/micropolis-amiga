# Wie Micropolis für AmigaOS schnell wurde

Micropolis ist das freie SimCity. Seine Simulation wurde für Unix-Workstations geschrieben, und seine Bilder zeichnete
X11. Diese Portierung läuft auf dem klassischen Amiga, vom 68020 mit ECS- oder AGA-Chipsatz bis zum 68060 mit Grafikkarte. Diese
Seiten beschreiben, was wir auf diesen Rechnern gemessen und geändert haben und wie jede Änderung geprüft wurde.

Sie richten sich an andere Amiga-Entwickler. Die meisten Verfahren passen auf jedes Programm, das eine Kachelkarte
zeichnet, im Hintergrund eine Simulation rechnet oder seine Ergebnisse unverändert halten muss, während der Code
schneller wird.

| Seite | Inhalt |
|---|---|
| [measuring.md](measuring.md) | Wie wir messen: taktgenaue Emulation, die E-Clock, das `DEBUG`-Log, Testoptionen und die Hash-Läufe, die eine bitgleiche Änderung belegen |
| [simulation.md](simulation.md) | Der Simulationskern: bitgleiche Umbauten der meistbenutzten Stellen, Erkenntnisse zum Compiler |
| [core-faults.md](core-faults.md) | Fünf Fehler im Originalcode der Simulation: Symptom, Ursache, Korrektur, Wirkung aufs Spiel und wie sie gefunden wurden |
| [timing.md](timing.md) | Der Spieltakt: feste 40 Hz aus dem timer.device, Aufholen auf langsamen Rechnern, Fahrzeuge, die zwischen den Schritten gleiten |
| [rtg.md](rtg.md) | Zeichnen auf Grafikkarten: nur geänderte Felder, Kachelsatz im Speicher der Karte, Wahl des schnelleren Wegs zur Laufzeit, Scrollen |
| [chipset.md](chipset.md) | Zeichnen auf AGA und ECS: Interleaved-Bitmaps gegen Farbflackern, eigene Chunky-to-Planar-Umrechnung, Blitter, Wahl nach CPU |

## Unsere Regeln

- **Erst messen.** Jede Änderung beginnt mit einer Zahl von einem echten Rechner oder einem taktgenauen Emulator und
  endet mit einer. Einige Ideen, die gut aussahen, waren in der Praxis langsamer, und diese Seiten sagen das auch.
- **Die Simulation darf sich nicht aus Versehen ändern.** Eine schnellere Fassung einer Funktion muss genau dieselben
  Ergebnisse liefern wie das Original. Die Originale bleiben im Quelltext hinter einem Schalter `-DNO_FAST_...`, und ein
  Skript vergleicht beide über alle Städte. Eine Änderung, die das Spiel verändert, ist eine eigene Entscheidung und wird
  als solche festgehalten ([CHANGELOG.md](../../CHANGELOG.md), [PORTING.md](../../PORTING.md)).
- **Systemfreundlich bleiben.** Keine direkten Hardwarezugriffe. Gezeichnet wird über die graphics.library oder unter
  Beachtung der Layer der Fenster, damit Menüs, Requester und andere Bildschirme weiter funktionieren.
- **Den Rechner wählen lassen.** Wo der beste Weg von der Hardware abhängt (CPU, Bus, Grafikkarte), misst oder prüft das
  Programm zur Laufzeit, und ein Tooltype kann die Wahl überstimmen.

## Die Rechner

| Rechner | Wofür |
|---|---|
| A2000, 68060 mit 50 MHz, Grafikkarte ZZ9000 im Zorro-II-Steckplatz | echte Hardware, RTG und ECS |
| A500, 68030 mit 40 MHz, Indivision ECS V4 (RTG) | echte Hardware, ECS und ein langsamer 16-Bit-Chip-Bus |
| WinUAE, 68030 mit Picasso II | nahe an einem typischen beschleunigten A3000/A4000 |
| WinUAE, taktgenauer 68030: A3000 mit ECS, AGA-Rechner mit 50 MHz | Chipsatz-Vergleiche |
| FS-UAE, A3000, 68030 mit 25 MHz, taktgenau, Picasso IV oder ECS | die meisten Zeiten auf diesen Seiten |
| FS-UAE, A4000, 68030 mit 25 MHz, taktgenau, AGA | Chipsatz-Tests (Emulatoren sind sich bei Chip-Bus-Zeiten uneinig, siehe [measuring.md](measuring.md)) |
| FS-UAE, A1200, 68020 mit 14 MHz, taktgenau, AGA | das kleinste Ziel |

Die Werkzeuge liegen in [tools/bench/](../../tools/bench/): `core_compare.sh` (bitgleicher Vergleich des Kerns),
`fsuae_run.sh` (führt Befehle in FS-UAE aus und wartet darauf) und `c2pbench.c` mit `C2PBench.script` (Kosten des
Zeichnens auf einem Chipsatz-Bildschirm, alle Varianten in einem Lauf auf einem echten Amiga).

[English version](../en/README.md)
