# Fehler im Originalcode der Simulation

Beim Beschleunigen der Simulation (siehe [simulation.md](simulation.md)) haben wir sie genau verglichen: den Amiga-Build
mit einem PC-Build, den alten Code mit dem neuen und unseren Kern mit
[MicropolisCore](https://github.com/SimHacker/MicropolisCore), der C++-Engine, die Don Hopkins aus demselben Code
abgeleitet hat. Dabei kamen vier Fehler im ursprünglichen C-Code von Micropolis (`upstream/src/sim`) ans Licht; auf
einen fünften hat uns Jeff Quast hingewiesen. Sie stecken in jeder Fassung, die daraus gebaut wurde.

Vier davon verändern, wie die Simulation weiterläuft. Die Korrektur war jedes Mal eine eigene Entscheidung, getroffen
nach Messungen über viele Städte und Startwerte, und jede steht im [CHANGELOG](../../CHANGELOG.md). Jede Änderung in
`src/core` ist mit einem Kommentar `Amiga port:` markiert und in [PORTING.md](../../PORTING.md) aufgeführt.

| Fehler | Datei | Korrigiert in | Wirkung aufs Spiel | MicropolisCore |
|---|---|---|---|---|
| [Die Bürgerabstimmung liest über ihre Tabelle hinaus](#1-die-bürgerabstimmung-liest-über-ihre-tabelle-hinaus) | `s_eval.c` | 0.8.18 | Problem-Stimmen etwa 7 % höher, Simulation fast immer unverändert | hat denselben Fehler (offener Pull Request #18 behebt ihn) |
| [Die Verkehrsdichte läuft über](#2-die-verkehrsdichte-läuft-über) | `s_traf.c` | 0.8.19 | viel Verkehr zählt; Städte mit viel Verkehr wachsen langsamer | richtig |
| [Eine geladene Stadt wird doppelt gezählt](#3-eine-geladene-stadt-wird-doppelt-gezählt) | `s_sim.c` | 0.8.19 | richtige erste Bewertung; kein künstliches Wachstum nach dem Laden | richtig |
| [Der Stadtname nach dem Speichern](#4-der-stadtname-nach-dem-speichern) | `s_fileio.c` | 0.8.20 | keine auf die Simulation; die Statuszeile zeigte Unsinn | nicht betroffen (andere Dateibehandlung) |
| [Zu viel Grün senkt den Bodenwert](#5-zu-viel-grün-senkt-den-bodenwert) | `s_scan.c` | 0.8.30 | Parks, Bäume und Wasser heben den Bodenwert und senken die Kriminalität wie gedacht | hat denselben Fehler |

## Wie die Fehler gefunden wurden

- **Hash-Läufe.** Mit fester Uhrzeit und festem Startwert gibt die Simulation nach jedem Schritt Prüfsummen aller ihrer
  Tabellen aus ([measuring.md](measuring.md)). Zwei Builds desselben Codes müssen dieselben Prüfsummen liefern. Wo nicht,
  zeigten der erste abweichende Schritt und die erste abweichende Tabelle auf die Ursache.
- **Link-Reihenfolge.** Eine Datei lieferte andere Ergebnisse, wenn sich nur die Reihenfolge der Objektdateien änderte.
  Richtiger C-Code kann davon nicht abhängen; Lesen außerhalb eines Feldes schon.
- **Vergleich mit MicropolisCore.** Wo sich dessen C++-Code in einer Kleinigkeit vom C-Code unterscheidet (eine
  Begrenzung, die Reihenfolge bei einem Zähler), ist meist einer der beiden falsch.
- **Viele Startwerte.** Ein einzelner Lauf einer Stadt ist chaotisch: Eine Zufallszahl mehr ändert alles danach.
  Wirkungen wurden über 14 bis 24 Städte mit bis zu 64 Startwerten und je 10 Spieljahren beurteilt, nicht aus einzelnen
  Läufen.

## 1. Die Bürgerabstimmung liest über ihre Tabelle hinaus

**Symptom.** Zunächst keines. Aber `s_eval.c` lieferte andere Ergebnisse, wenn sich nur die Link-Reihenfolge des
Programms änderte, sogar mit `-O1`. Das sah lange wie ein Compilerfehler aus.

**Ursache.** `VoteProblems()` lässt 100 Bürger über die Probleme der Stadt abstimmen (Kriminalität, Verschmutzung,
Wohnungen, Steuern, Verkehr, Arbeitslosigkeit, Feuer). Dabei geht es bis zu 600-mal reihum durch die Problemtabelle:

```c
short ProblemTable[PROBNUM];              /* PROBNUM ist 10; Einträge 0..6 werden benutzt, 7..9 sind 0 */
short ProblemVotes[PROBNUM];
...
while ((z < 100) && (count < 600)) {
  if (Rand(300) < ProblemTable[x]) {
    ProblemVotes[x]++;
    z++;
  }
  x++;
  if (x > PROBNUM) x = 0;                 /* Original: x erreicht 10 */
  count++;
}
```

Mit `>` erreicht der Index `PROBNUM` (10): Jeder elfte Versuch liest `ProblemTable[10]` und schreibt `ProblemVotes[10]`,
eins hinter dem Ende beider Felder. Was der Linker hinter die Tabelle gelegt hat, entscheidet, ob dieser Versuch eine
Stimme ist, und ein Schreiben in `ProblemVotes[10]` verändert die Nachbarvariable.

**Korrektur.** `if (x >= PROBNUM) x = 0;`

**Wirkung.** Gemessen über 4 Städte, 3 Startwerte und 5 Spieljahre: 11 von 12 Läufen blieben bitgleich, weil die
Abstimmungsschleife fast immer alle 600 Versuche durchläuft und `Rand()` gleich oft aufruft. Ein Lauf wich nach etwa 3
Jahren ab, um weniger als 1 % der Bevölkerung. Die Problem-Prozente in der Bewertung sind etwa 7 % höher, weil kein
Versuch mehr auf den elften Platz verschwendet wird; ihre Reihenfolge bleibt gleich.

**Anderswo.** MicropolisCore hat denselben Fehler in `voteProblems()`. Ein Pull Request dort
([SimHacker/MicropolisCore#18](https://github.com/SimHacker/MicropolisCore/pull/18)) macht dieselbe Änderung.

## 2. Die Verkehrsdichte läuft über

**Symptom.** Auf den meistbefahrenen Straßen flackerte die Animation für starken Verkehr an und aus, und die
Verkehrskarte zeigte Lücken.

**Ursache.** Wenn ein Auto aus einer Zone sein Ziel erreicht, addiert `SetTrafMem()` in `s_traf.c` 50 zur
Verkehrsdichte jedes Straßenfelds auf dem Weg. Die Dichte steht in einem Byte (`TrfDensity`, 0 bis 255):

```c
z = TrfDensity[SMapX >>1][SMapY >>1];
z += 50;
if ((z > 240) && (!Rand(5))) {           /* nur in einem von fünf Fällen ... */
  z = 240;
  ...                                     /* ... den Polizeihubschrauber dorthin schicken */
}
TrfDensity[SMapX >>1][SMapY >>1] = z;     /* 290 wird als 34 gespeichert */
```

Auf 240 begrenzt wird nur zusammen mit dem Hubschrauber, in einem von fünf Fällen. In den anderen vier wird
240 + 50 = 290 im Byte als 34 gespeichert. So fielen die meistbefahrenen Straßen immer wieder auf fast keinen Verkehr
zurück.

**Korrektur.** Eine Zeile nach dem Hubschrauber-Block: `if (z > 240) z = 240;`. Der Aufruf `Rand(5)` bleibt, wo er ist,
damit sich die Folge der Zufallszahlen nicht ändert.

**Wirkung.** Das Spiel wird schwerer, weil viel Verkehr jetzt zählt. Felder mit starkem Verkehr sind 2- bis 4-mal so
häufig, die Verschmutzung ist bis zu 4 Punkte höher, und Städte mit viel Verkehr wachsen langsamer. Über 14 Städte mit je
64 Startwerten gibt es nach 5 Jahren etwa 7 % weniger Einwohner, nach 10 Jahren 6 % (Wetcity -19 %, Haight -13 %), das
Geld liegt ein paar Prozent niedriger. Bessere Straßennetze und Schienen helfen. Gespeicherte Städte bleiben gültig.

**Anderswo.** MicropolisCore begrenzt den Wert in jedem Fall.

## 3. Eine geladene Stadt wird doppelt gezählt

**Symptom.** Gleich nach dem Laden einer Stadt zeigte die Titelleiste die richtige Bevölkerung, ein paar Sekunden später
bei der ersten Bewertung das Doppelte (Haight 214.260, dann 428.260), ein Spieljahr später wieder den richtigen Wert. Die
Punktzahl der Stadt fiel bei der zweiten Bewertung stark (Kobe 700 auf 480), und Städte wuchsen in den ersten Monaten
nach dem Laden ungewöhnlich schnell.

**Ursache.** Die Simulation läuft in 16 Phasen. Die Phasen 1 bis 8 durchlaufen je ein Achtel der Karte und zählen das
Gefundene zur Volkszählung; Phase 0 setzt die Zählung zurück und bewertet die Stadt. `SimFrame()` erhöht den Phasenzähler
*bevor* es eine Phase ausführt:

```c
  if (++Fcycle > 1023) Fcycle = 0;        /* Ende von SimFrame() im Original */
/*  if (InitSimLoad) Fcycle = 0; */
  Simulate(Fcycle & 15);
```

Nach dem Laden durchläuft `DoSimInit()` einmal die ganze Karte (die Zählung ist jetzt vollständig) und setzt
`Fcycle = 0`. Die erste Phase nach dem Laden ist also 1, nicht 0. Die auskommentierte Zeile zeigt, dass sich die
ursprünglichen Autoren diese Stelle angesehen haben; sie ist in keiner Fassung aktiv. Die Phasen 1 bis 8 zählen ein
zweites Mal obendrauf, und die erste Bewertung sieht alles doppelt: die Bevölkerung, aber auch Polizei- und
Feuerwachen. Schlimmer noch: Der Zähler für die Auswertungen steht noch auf 0, deshalb laufen die Auswertungen für
Kriminalität, Feuer, Verschmutzung und Bevölkerungsdichte alle im selben Durchgang mit diesen doppelten Karten. Die
Kriminalität ist für etwa 18 Schritte viel zu niedrig (Wetcity 56 statt 90), und die Stadt wächst künstlich.

**Korrektur.** `Fcycle = 1023;` in `DoSimInit()`: Die nächste Erhöhung springt auf 0, und Phase 0 kommt zuerst.

**Wirkung.** Die erste Bewertung nach dem Laden stimmt. Über 14 Städte mit je 64 Startwerten: Die Punktzahl nach dem
ersten Jahr ist etwa 150 Punkte höher, die Einwohner sind in den ersten zwei Jahren etwa 5 % weniger (das künstliche
Wachstum fehlt), und nach 10 Jahren sind die Städte so wie vorher (kein nachweisbarer Unterschied). Das Geld bleibt
gleich.

**Anderswo.** MicropolisCore hat diesen Fehler nicht: Sein `simulate()` führt zuerst die aktuelle Phase aus und erhöht
den Zähler am Ende.

## 4. Der Stadtname nach dem Speichern

**Symptom.** Nach *Stadt speichern* zeigte die Statuszeile `? ???` oder anderen Unsinn statt des Stadtnamens (GitHub-Issue
#6). Beim Speichern direkt in die Wurzel eines Laufwerks (`DH0:name.cty`) hieß die Stadt `DH0:name`.

**Ursache.** `SaveCityAs()` in `s_fileio.c` schneidet Endung und Pfad vom Dateinamen ab, legt eine eigene Kopie des
Rests an und übergibt dann den falschen Zeiger an `setCityName()`: `cp`, der in den Puffer des Aufrufers zeigt, statt der
Kopie. Der Puffer des Aufrufers ist gleich nach dem Speichern weg. Beim Laden wurde schon immer eine Kopie benutzt. Und der
Pfad wurde nur nach einem `/` abgeschnitten, was für AmigaDOS-Namen wie `DH0:name` nicht reicht.

**Korrektur.** `setCityName(filename)` mit der Kopie, und der Pfad wird auch nach einem `:` abgeschnitten.

**Wirkung.** Keine auf die Simulation.

## 5. Zu viel Grün senkt den Bodenwert

**Symptom.** Mehr Parks oder Bäume konnten den Bodenwert einer Stadt senken und die Kriminalität erhöhen. Jeff Quast hat
das durch Versuche gefunden und beschreibt es in seinem Artikel
[A Perfect SimCity](https://www.jeffquast.com/post/a-perfect-simcity/) als „park overflow“: Schon wenn mehr als etwa die
Hälfte eines Blocks grün ist, schadet es. In einem Kommentar zu Pull Request #18 bei MicropolisCore hat er uns darauf
hingewiesen.

**Ursache.** `PTLScan()` zählt für jeden Baum, Park und jedes Wasserfeld in einem 4x4-Block 15 Punkte (`Qtem`, höchstens
16 x 15 = 240). `SmoothTerrain()` in `s_scan.c` mittelt dann jeden Block mit seinen vier Nachbarn in `TerrainMem`, und
`PTLScan()` zählt das zum Bodenwert:

```c
TerrainMem[x][y] = (unsigned char)((z >>2) + Qtem[x][y]) >>1;   /* Original */
```

Die Umwandlung in ein Byte kommt vor dem Halbieren. Die Summe aus dem Durchschnitt der Nachbarn und dem eigenen Wert kann
480 erreichen; ab 256 läuft sie über. Ein Viertel mit 9 grünen Feldern in jedem Block ergibt 135 + 135 = 270, gespeichert
als 14 und halbiert 7 statt 135.

**Korrektur.** Die Klammer um das Halbieren: `(unsigned char)(((z >>2) + Qtem[x][y]) >>1)`. Der Amiga-Build rechnet damit
bitgleich zum PC-Build (4 Städte, 96 Schritte).

**Wirkung.** Gemessen über 25 Städte mit je 64 Startwerten und 10 Spieljahren. 23 Städte sind betroffen; die beiden
anderen haben kein Grün. Der Mittelwert der Geländekarte verdoppelt sich oft (Southpac 92 auf 209), der Überlauf
passierte also ständig. Nach 10 Jahren: Bodenwert in den meisten Städten 2 bis 10 % höher, in grünen Städten viel mehr
(Southpac +51 %, Happisle +39 %, Wetcity +27 %, Haight +26 %); Kriminalität 1 bis 4 % niedriger, in grünen Städten bis
29 % (Southpac). Die Bevölkerung ändert sich wenig und in beide Richtungen (-8 % bis +8 %, meist im Rauschen). Die
Punktzahl ändert sich in den meisten Städten wenig, sinkt aber in sehr grünen (Happisle -24 %, Med_isle -12 %), weil die
Bewertung einen hohen Bodenwert als Problem „Wohnkosten“ zählt (Bodenwert x 0,7). Das ist Originalverhalten.

**Anderswo.** MicropolisCore hat dieselbe Zeile in `smoothTerrain()` (`scan.cpp`). Jeff Quast hat dort keine Korrektur
eingereicht, weil MicropolisCore das Originalverhalten beibehält.

Er hat auch den Wert für die Arbeitslosigkeit genannt, der negativ wird, wenn es mehr Arbeitsplätze als Einwohner gibt,
und dann die Punktzahl hebt. Wir haben auch ihn gemessen (er ist in 20 von 25 Städten negativ, die Bevölkerung bleibt
gleich, die Punktzahl sinkt mit Begrenzung um 5 bis 12 %) und ihn gelassen: Er wirkt eher wie eine gewollte Belohnung als
wie ein Fehler, und eine Begrenzung würde die Szenarien Tokyo, Boston und Rio erschweren, die eine Punktzahl über 500
verlangen.

## Keine Fehler des Codes

Zwei andere Probleme sahen wie Fehler der Simulation aus, waren aber keine:

- **GCC 6.5 mit `-O2`** hat `s_traf.c` und `s_zone.c` falsch übersetzt (der m68k-Durchgang `peephole2`): Der Verkehr blieb
  aus, zu wenige Einwohner wurden gezählt. Das ist ein Compilerfehler; GCC 16 übersetzt denselben Code richtig (siehe
  [simulation.md](simulation.md)).
- **Das Tempo hing bis 0.8.19 vom Bildschirm ab.** Das lag an der Amiga-Oberfläche, nicht am Kern (siehe
  [timing.md](timing.md)).

[English version](../en/core-faults.md)
