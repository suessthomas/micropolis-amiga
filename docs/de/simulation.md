# Der Simulationskern

Die Simulation ist der ursprüngliche C-Code von Micropolis aus den späten 1980er Jahren (`src/core`). Er wurde für
32-Bit-Unix-Workstations mit großen Caches geschrieben. Auf einem 68030 mit 25 MHz brauchte eine große Stadt für manche
Schritte bis zu 0,6 s, und das Bild stand währenddessen still. Ziel war, sie schneller zu machen, **ohne ein einziges
Ergebnis zu ändern**.

## Wo die Zeit bleibt

Ein Simulationsschritt (`SimFrame`) führt eine von 16 Phasen aus. Die Phasen 1 bis 8 durchlaufen jeweils ein Achtel der
Karte (`MapScan`), die übrigen die regelmäßigen Auswertungen: Stromnetz, Verschmutzung und Bodenwert, Kriminalität,
Bevölkerungsdichte, Feuerwehr- und Polizeiabdeckung und die Bewertung der Stadt.

Ein Profil auf einem taktgenauen 68030 (Build ohne Oberfläche, Haight und Kobe) ergab:

| Teil | Anteil an der Simulationszeit |
|---|---|
| `MapScan` (Phasen 1-8), etwa 40 ms pro Achtel der Karte | etwa 85 % |
| `DoPowerScan` (Stromnetz, Phase 11) | 5-9 %, aber bis zu 640 ms in einem Schritt |
| Verschmutzung/Bodenwert, Kriminalität, Bevölkerungsdichte, Feuer | je ein paar % |

Innerhalb von `MapScan` fand ein PC-Profil mit Aufrufzählung pro Achtel der Karte (Haight) etwa 850 Aufrufe von
`SetZPower`, 300 von `DoRoad`, 1500 Aufrufe der Verkehrssuche (`TryGo`, `RoadTest`, `GetFromMap`, `MoveMapSim`) und 400
Zufallszahlen. Viele kleine Funktionen mit je wenigen Befehlen: Aufrufe und wiederholte Adressrechnung kosteten mehr als
die eigentliche Arbeit.

## Wie die meistbenutzten Stellen umgebaut wurden

Die Umbauten folgen ein paar Regeln, die für jeden alten C-Code auf dem 68k gelten:

- **Die Reihenfolge von allem mit Nebenwirkungen bleibt.** Die Simulation zieht Zufallszahlen; ein Aufruf mehr oder
  weniger ändert die ganze Zukunft der Stadt. Jede umgebaute Funktion macht dieselben `Rand()`-Aufrufe in derselben
  Reihenfolge und schreibt dieselben Felder in derselben Reihenfolge.
- **Die Karte spaltenweise adressieren, einmal.** `Map[x][y]` geht bei jedem Zugriff über eine Tabelle von Zeigern. Die
  schnellen Fassungen holen den Spaltenzeiger einmal (`short *col = Map[x]`) und laufen daran entlang, oder sie führen
  einen flachen Index mit, der um +1 / -1 / +WORLD_Y verschoben statt ausmultipliziert wird.
- **Kleine Hilfsfunktionen einbetten.** `SetZPower()` und `DoRoad()` stehen ausgeschrieben in `MapScan`; die fünf
  Funktionen der Verkehrssuche sind eine Schleife in `TryDrive()` mit der Position in Registern.
- **Randprüfungen durch einen Rand ersetzen.** Die Stromnetz-Suche führt eine eigene Zustandskarte mit einem Byte pro
  Feld und einem Rand aus „leitet nicht“-Feldern. Eine Nachbarprüfung ist dann ein einziger Speicherzugriff, ohne die
  Kartenränder zu prüfen.
- **Vergleichsketten durch eine Tabelle ersetzen.** `PTLScan()` hat jedes Feld mit einer Reihe von Bereichsprüfungen
  eingeordnet (Wasser, Bäume, Straße, Schiene, Industrie ...). Jetzt liefert eine Tabelle mit 1024 Einträgen Gelände,
  Bodenwert-Kennzeichen und Verschmutzung in einem Zugriff, und die vier Felder einer halb so großen Zelle werden ohne
  Verzweigungen addiert.

Die Originale bleiben in den Dateien, sodass ein Build mit `-DNO_FAST_TRAFFIC`, `-DNO_FAST_MAPSCAN`,
`-DNO_FAST_POWERSCAN` oder `-DNO_FAST_SCAN` den alten Code ausführt.
[`core_compare.sh`](../../tools/bench/core_compare.sh) vergleicht beide (siehe [measuring.md](measuring.md)): Jeder Umbau
ist über 25 Städte, 6 Startwerte und 10 Spieljahre bitgleich. Die Stromnetz-Suche lief zusätzlich auf 600 Zufallskarten,
280 davon mit zu wenig Strom, weil die Suche dann früh aufhört.

[PORTING.md](../../PORTING.md) führt jede geänderte Funktion des Originals auf.

## Ergebnisse

Emulierter A3000, 68030 mit 25 MHz, taktgenau:

| | vorher | nachher |
|---|---|---|
| 24 Simulationsschritte, Kobe | 8,1 s | 5,3 s |
| 24 Simulationsschritte, Haight | 9,0 s | 6,2 s |
| Stromnetz-Suche, Haight | 640 ms | 97 ms |
| Verschmutzung/Bodenwert, Haight | 140 ms | 73 ms |
| längster einzelner Schritt im Spiel | etwa 0,6 s | etwa 0,1 s |

Die Stromnetz-Suche hatte drei Fassungen: zuerst derselbe Weg ohne Funktionsaufrufe (640 auf 180 ms), dann die
Zustandskarte mit Rand (130 ms), dann das Setzen der Strom-Bits während des Wegs, wie im Original (97 ms). Der Weg kostet
jetzt etwa 35 Befehle pro Feld; noch weiter ginge es nur, wenn die Felder in einer anderen Reihenfolge besucht würden, und
das ändert die Ergebnisse.

## Compiler

Der Cross-Compiler ist GCC im Docker-Image `sacredbanana/amiga-compiler`.

- **GCC 6.5 hat den Kern mit `-O2` falsch übersetzt.** Der Verkehr blieb aus, zu wenige Einwohner wurden gezählt, die
  Nachfrage-Regler liefen an ihre Grenzen. Dateiweise Übersetzung mit `-O2` und Vergleich der Hashes fand zwei Ursachen.
  Der m68k-Durchgang `peephole2` veränderte `s_traf.c` und `s_zone.c` (abgeschaltet mit `-fno-peephole2`). Und `s_eval.c`
  lieferte sogar mit `-O1` andere Ergebnisse, wenn sich nur die Link-Reihenfolge änderte: ein Fehler im Originalcode
  (unten).
- **GCC 16** übersetzt den Kern mit `-O1`, `-O2` und `-O3` bitgleich und identisch zum PC-Build.
- **`-O2` gegenüber `-O1`**: 2-4 % schneller auf dem taktgenauen 68030. **`-O3`**: etwa 7 % schneller, aber der Kern
  wächst von 79 auf 139 KB. Wir sind bei `-O2` geblieben: Auf einem echten 68020/030 mit 256 Byte Befehlscache kann
  größerer Code langsamer sein, und der Emulator zeigt das nicht zuverlässig.
- `-m68030` und `-mtune=68030` erzeugen denselben Code wie `-m68020`. `-m68020-60` ist etwa 2 % schneller.
- `-m68060 -msoft-float` entfernt die 64-Bit-Multiplikationen (die auf einem 68060 eine Ausnahme auslösen und dort in
  Software nachgebildet werden); `-m68020-60` tut das nicht.

## Fehler des Originalcodes

Der Vergleich mit der C++-Engine [MicropolisCore](https://github.com/SimHacker/MicropolisCore) und Läufe mit vielen
Startwerten fanden drei Fehler, die das Spiel verändern (und einen vierten, der nur den Stadtnamen nach dem Speichern
zerstörte); auf einen fünften, zu viel Grün senkt den Bodenwert, hat uns Jeff Quast hingewiesen. Jeder war eine eigene Entscheidung und steht im [CHANGELOG](../../CHANGELOG.md). Hier kurz; Symptom,
Originalcode, Korrektur und gemessene Wirkung stehen in [core-faults.md](core-faults.md).

- **Die Bürgerabstimmung las über ihre Tabelle hinaus** (`VoteProblems()` in `s_eval.c`, korrigiert in 0.8.18).
  `if (x > PROBNUM) x = 0` muss `>=` heißen: Jeder elfte Versuch las `ProblemTable[10]` und schrieb `ProblemVotes[10]`,
  eins hinter dem Ende beider Felder. Das Ergebnis hing davon ab, was der Linker dahinter legte. MicropolisCore hat
  denselben Fehler.
- **Die Verkehrsdichte lief über** (`s_traf.c`, korrigiert in 0.8.19). Die Dichte einer Straße ist ein Byte, und
  240 + 50 wurde als 34 gespeichert. Die meistbefahrenen Straßen fielen so immer wieder auf fast keinen Verkehr zurück.
  Die Begrenzung auf 240, wie in MicropolisCore, lässt viel Verkehr wirklich zählen: In 14 Städten mit je 64 Startwerten
  gibt es nach 5 Jahren etwa 7 % weniger Einwohner.
- **Eine geladene Stadt wurde doppelt gezählt** (`DoSimInit()` in `s_sim.c`, korrigiert in 0.8.19). `SimFrame()` erhöht
  den Phasenzähler, bevor es eine Phase ausführt, deshalb war der erste Schritt nach dem Laden Phase 1, nicht 0. Die
  Phasen 1-8 zählten auf die volle Zählung von `DoSimInit()` drauf, und die erste Bewertung sah die doppelte Bevölkerung,
  mit doppelt gezählten Polizei- und Feuerwachen. Eine Zeile behebt es: `Fcycle = 1023` (die nächste Erhöhung springt
  auf Phase 0).

## Was noch bleibt

Phase 11 (das Stromnetz) einer großen Stadt braucht auf einem 68030 mit 25 MHz noch etwa 0,1 s. Alle anderen Schritte
sind kürzer. Mit `DEBUG` nennt das Log jeden Schritt über 80 ms (`long step:`).

[English version](../en/simulation.md)
