# Micropolis for AmigaOS: documentation / Dokumentation

How the Amiga port of Micropolis, the open-source SimCity, was made fast on 68020 to 68060 machines, on graphics cards
and on AGA/ECS: what we measured, what we changed, and how every change was checked.

Wie die Amiga-Portierung von Micropolis, dem freien SimCity, auf Rechnern vom 68020 bis zum 68060, auf Grafikkarten und
auf AGA/ECS schnell wurde: was wir gemessen und geändert haben, und wie jede Änderung geprüft wurde.

| English | Deutsch | |
|---|---|---|
| [Overview](en/README.md) | [Übersicht](de/README.md) | Rules, machines, tools · Regeln, Rechner, Werkzeuge |
| [Measuring](en/measuring.md) | [Messen](de/measuring.md) | Emulation, `DEBUG` log, hash runs · Emulation, `DEBUG`-Log, Hash-Läufe |
| [The simulation core](en/simulation.md) | [Der Simulationskern](de/simulation.md) | Bit-identical rewrites, compiler · Bitgleiche Umbauten, Compiler |
| [Faults in the original code](en/core-faults.md) | [Fehler im Originalcode](de/core-faults.md) | Five faults and their fixes · Fünf Fehler und ihre Korrektur |
| [The game clock](en/timing.md) | [Der Spieltakt](de/timing.md) | timer.device, catching up · timer.device, Aufholen |
| [Graphics cards (RTG)](en/rtg.md) | [Grafikkarten (RTG)](de/rtg.md) | Changed cells, tile atlas, scrolling · Geänderte Felder, Kachelatlas, Scrollen |
| [AGA and ECS](en/chipset.md) | [AGA und ECS](de/chipset.md) | Interleaved, own c2p, blitter · Interleaved, eigene C2P, Blitter |

The tools are in / Die Werkzeuge liegen in [`tools/bench/`](../tools/bench/).
