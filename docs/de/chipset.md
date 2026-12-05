# Zeichnen auf AGA und ECS

Seit 0.8.9 läuft das Spiel auch ohne Grafikkarte. AGA-Bildschirme zeigen alle 256 Farben. Auf OCS/ECS (16 Farben in
Hires) werden die Farben des Spiels auf eine feste Palette von 16 abgebildet, die beim Start aus den Farben gewählt wird,
die die Kachelgrafik am meisten benutzt. Das Bild wird in denselben Bildpuffer mit einem Byte pro Pixel gemalt wie auf
RTG ([rtg.md](rtg.md)). Der Chipsatz-Bildschirm braucht deshalb eine Chunky-to-Planar-Umrechnung (C2P): Die 8 (oder 4)
Bits jedes Pixels gehen in 8 (oder 4) getrennte Bitplanes.

Bis 0.8.20 erledigte das `WriteChunkyPixels()` der graphics.library (V40, Kickstart 3.1).

## Farbflackern beim Scrollen (Issue #45)

Auf echter Hardware und in WinUAE zeigte die Karte beim Scrollen falsche Farben, am deutlichsten an den Straßen. Zwei
frühere Versuche halfen nicht: auf den Blitter warten, bevor die CPU neue Kacheln schreibt (0.8.10), und das Bild mit der
CPU statt mit dem Blitter verschieben (0.8.11, langsamer und ruckeliger, in 0.8.12 zurückgenommen).

Ein Video aus WinUAE (AGA, 50 Bilder pro Sekunde) zeigte die Ursache. In jedem Bild einer Scroll-Bewegung war die **ganze
Karte** voller falscher Farben, nicht nur die Straßen. Eine normale Bitmap hält jede Ebene in einem eigenen
Speicherblock, deshalb verschiebt `ClipBlit` erst Ebene 0 vollständig, dann Ebene 1 und so weiter bis Ebene 7. Für 8
Ebenen mit 496x448 Pixeln dauert das länger als ein Videobild. In der Zwischenzeit zeigt der Bildschirm manche Ebenen
schon verschoben und andere noch nicht, und das ergibt Mischfarben. Beim Scrollen kommt der nächste Schritt, bevor der
letzte fertig ist, das Bild stimmt also nie.

**Die Lösung ist ein einziges Tag:** `SA_Interleaved, TRUE` für Chipsatz-Bildschirme. Eine Interleaved-Bitmap legt Zeile 0
aller Ebenen hintereinander, dann Zeile 1 aller Ebenen und so weiter. Ein Blit verschiebt dann alle Ebenen einer Zeile
zusammen. Höchstens ein kurzer Riss zwischen dem schon verschobenen und dem noch nicht verschobenen Teil bleibt, aber die
Farben stimmen immer. Das Tempo bleibt gleich (A3000 ECS, 640x512, 16 Farben: 76 ms pro Scroll-Schritt in beiden
Fällen). Im Log steht `bitmap: interleaved`.

Ein zweites Video nach der Änderung zeigte in allen Scroll-Bildern richtige Farben, mit gelegentlich einem Riss für ein
einzelnes Bild. Doppelpufferung würde auch den Riss beseitigen, ist aber mit Intuition-Fenstern und Menüs auf demselben
Bildschirm viel mehr Arbeit.

## Was die Umrechnung kostet

[`tools/bench/c2pbench.c`](../../tools/bench/c2pbench.c) öffnet einen 640x512-Chipsatz-Bildschirm mit einem
Hintergrundfenster, wie das Spiel, und misst die Wege, auf denen ein 16x16-Feld in die Bitplanes kommt. Es liegt im
Release-Archiv als `Tools/C2PBench`; `Execute Tools/C2PBench.script` im Micropolis-Ordner startet es mit 4 und 8 Ebenen,
interleaved und nicht, und schreibt alle Ergebnisse mit CPU, Kickstart und Bibliotheksversionen nach
`RAM:C2PBench.txt`. Es misst nur Chipsatz-Bildschirme: Auf einem Rechner mit Grafikkarte lehnt es deren Modi ab.

**Echte Hardware**, ECS mit 4 Ebenen (16 Farben), interleaved, AmigaOS 3.2, Mikrosekunden pro Feld:

| Weg | A500, 68030 40 MHz | A2000, 68060 50 MHz |
|---|---|---|
| `WriteChunkyPixels`, ein Feld pro Aufruf | 953 | 310 |
| `WriteChunkyPixels`, eine ganze Zeile von Feldern | 639 | 127 |
| `WriteChunkyPixels`, ganzer Ausschnitt | 619 | 148 |
| Blitter, `BltBitMap` direkt in die Bitmap | 497 | 293 |
| eigene C2P, 16 Pixel, ein Feld | **409** | **182** |
| eigene C2P, 16 Pixel, zwei Felder nebeneinander | 434 | 140 |
| eigene C2P, 16 Pixel, ganzer Ausschnitt | 360 | 155 |
| eigene C2P, 32 Pixel, ganzer Ausschnitt | 384 | 152 |
| Kopie Fast-RAM nach Chip-RAM | 0,96 MB/s | 1,14 MB/s |

- Auf dem A500 ist unsere C2P 1,7- bis 2,3-mal so schnell wie `WriteChunkyPixels`, bei einzelnen Feldern und großen
  Flächen.
- Auf dem A2000 ist sie bei einzelnen Feldern 1,7-mal so schnell und bei großen Flächen gleich schnell. Dort ist der
  Chip-Bus die Grenze: Bei 1,14 MB/s brauchen allein die 128 Byte eines Feldes mit 4 Ebenen etwa 110 µs.

**Emulatoren** zeichneten ein anderes Bild (Mikrosekunden pro Feld):

| Weg | WinUAE A3000, 68030 25 MHz, ECS, 32-Bit-Chip-Bus | WinUAE, 68030 50 MHz, AGA, 8 Ebenen | FS-UAE A4000, 68030 25 MHz, AGA, 8 Ebenen |
|---|---|---|---|
| `WriteChunkyPixels`, ein Feld | 487 | 646 | 1295 |
| `WriteChunkyPixels`, eine ganze Zeile | 150 | 194 | 757 |
| eigene C2P, 16 Pixel, ein Feld | 397 | 447 | 408 |
| eigene C2P, 16 Pixel, ganzer Ausschnitt | 138 | 190 | 272 |
| eigene C2P, 32 Pixel, ganzer Ausschnitt | 400 | 338 | 329 |
| Kopie Fast-RAM nach Chip-RAM | 2,0 MB/s | 3,8 MB/s | 6,1 MB/s |

Unser Code kostet überall ungefähr gleich viel. `WriteChunkyPixels` schwankt um den Faktor vier: schnell auf dem A3000
mit seinem 32-Bit-Chip-Bus, langsam auf dem A500 mit seinem 16-Bit-Bus. Der wahrscheinliche Grund (nicht bewiesen):
`WriteChunkyPixels` macht mehr oder kleinere Zugriffe auf das Chip-RAM als unser Code, der jedes Ebenenwort genau einmal
schreibt und nie aus dem Chip-RAM liest. Auf einem langsamen Bus mit Wartezyklen macht das den Unterschied. Die
Emulatoren lagen also nicht falsch, sie haben verschiedene Rechner nachgebildet; es zählt der Rechner, auf dem das Spiel
läuft, und deshalb misst das Spiel selbst (unten).

## Unsere eigene C2P

[`src/amiga/c2p.h`](../../src/amiga/c2p.h) benutzt das aus der Demoszene bekannte Merge-Verfahren. Vier Langwörter
enthalten 16 Pixel, je eines pro Byte. Ein Merge tauscht Bitgruppen zwischen zwei Registern:

```c
#define C2P_M(a, b, s, m) do { ULONG t_ = (((a) >> (s)) ^ (b)) & (m); (b) ^= t_; (a) ^= t_ << (s); } while (0)
```

Zehn Merges mit Verschiebungen um 8, 4, 16, 2 und 1 machen aus den vier Langwörtern acht 16-Bit-Ebenenwörter: `a` hält
dann Ebene 7 im oberen und Ebene 3 im unteren Wort, `b` die Ebenen 5 und 1, `c` 6 und 2, `d` 4 und 0. Die Reihenfolge
haben wir nicht aus einem Buch. Ein kleines Python-Skript hat alle Reihenfolgen der fünf Verschiebungen und alle
Paarungen der Register durchprobiert, jede an beschrifteten Bits nachgerechnet und die Folgen ausgegeben, die ganze
Ebenen in Pixelreihenfolge ergeben. Ein zweites Skript hat die gewählte Folge an Tausenden zufälliger Pixelblöcke
nachgerechnet. Im Spiel und in `c2pbench` bestätigt `ReadPixelArray8` das Ergebnis: 0 falsche Pixel.

Die 32-Pixel-Fassung (acht Langwörter, 20 Merges in der klassischen Reihenfolge 16, 8, 4, 2, 1, ein Langwort pro Ebene)
wurde auf dieselbe Weise gefunden.

### Sicher in die Bitplanes schreiben

Die Umrechnung schreibt direkt in die Bitmap des Bildschirms. Um systemfreundlich zu bleiben, geht `c2p_layer()` in
`main.c` durch den Layer des Fensters, wie es die graphics.library auch tun würde:

- `LockLayerRom()` auf den Layer des Fensters, damit sich in der Zwischenzeit kein Menü und kein Fenster bewegt;
- jedes `ClipRect` des Layers, das nicht `obscured` ist (im 3.2-NDK heißt das Feld `obscured`, in älteren Headern
  `lobs`), mit dem zu zeichnenden Rechteck schneiden;
- Teile, die auf einer 16-Pixel-Spalte beginnen und enden, gehen durch unsere C2P; andere Teile (der Rand eines Fensters
  über der Karte) durch `WriteChunkyPixels`, nur für diesen Teil;
- vorher `WaitBlit()`, weil ein Scroll- oder Kachel-Blit noch am selben Speicher arbeiten kann.

Menüs, Requester und Fenster darüber bleiben unversehrt. Auf Bildschirmen mit 16 Farben gehen die Pixel beim Laden durch
die Tabelle für die Farbabbildung.

### Stolperfallen

- **GCC hat den 16-Pixel-Schritt nicht eingebettet.** Die Hilfsfunktion war `static inline`, und GCC hat sie trotzdem für
  alle 16 Pixel als Funktion aufgerufen, mit den Argumenten auf dem Stack. Das machte die Umrechnung halb so schnell
  (FS-UAE: 498 statt 272 µs). `__attribute__((always_inline))` hat es behoben. Bei heißen Schleifen die
  Assembler-Ausgabe (`-S`) prüfen.
- **Eine Funktion für alle Varianten war langsamer.** Die Schleifen sind nach Tiefe (8 oder 4), Farbabbildung und Breite
  spezialisiert, damit pro Pixel keine Abfrage läuft. Mit allen sechs Varianten in einer Funktion hat die
  Registerverteilung der 32-Pixel-Schleife die 16-Pixel-Schleife verdorben (427 statt 272 µs). Jede Variante ist jetzt
  eine eigene Funktion.
- **Die Schleife ist größer als der Cache des 68030.** Die innere Schleife der 8-Ebenen-Fassung ist übersetzt 270 Byte
  lang, die Zeilenschleife darum 364 Byte; der Befehlscache des 68020/030 fasst 256. Der Platz geht an zehn `andi.l` mit
  6-Byte-Konstanten, eine 16-Bit-Vertauschung, die GCC aus 9 Befehlen baut, wo 5 reichen, und Zeiger für 8 Ebenen, die
  nicht in die Adressregister passen. Eine Assembler-Schleife mit den Masken in Registern und einem Zeiger für alle
  Ebenen einer Interleaved-Bitmap sollte deutlich unter 256 Byte bleiben; was das auf echter Hardware bringt, ist offen.

## 16 oder 32 Pixel

Auf dem Papier ist die 32-Pixel-Fassung besser: gleich viele Merges pro Pixel und halb so viele Schreibzugriffe aufs
Chip-RAM. In der Praxis hat sie überall verloren oder gleichgezogen, wo wir gemessen haben: auf dem A500 (68030) 384 gegen
360 µs pro Feld bei großen Flächen und 484 gegen 409 bei einzelnen Feldern, auf dem A2000 (68060, 16-Bit-Chip-Bus) in C2PBench etwa
gleich und in der Kalibrierung des Spiels 283 gegen 233 µs, in WinUAE auf einem A3000 mit 32-Bit-Chip-Bus 400 gegen 138. Sie braucht acht Langwörter plus Hilfswerte
gleichzeitig, und der 68k hat acht Datenregister: GCC lagert einige auf den Stack aus. Auf einem 16-Bit-Chip-Bus sind
Langwort-Schreibzugriffe ohnehin zwei Zugriffe.

Deshalb sind **16 Pixel der Standard**. Nur ein 68040/060 mit 32-Bit-Chip-Bus (ein A3000 oder A4000 mit solcher Karte)
könnte von 32 Pixeln profitieren, und das hat noch niemand gemessen; dort misst `BLIT=auto` beide (unten). Der Tooltype
`C2P=16` oder `C2P=32` legt die Breite fest, und `BLIT=wcp` holt `WriteChunkyPixels` zurück. Das Log zeigt die Wahl,
etwa `blit: chipset auto, merge 0, c2p 16 pixels`.

## Der Kachelsatz auf dem Chipsatz, und die Wahl zur Laufzeit

Der Atlas aus [rtg.md](rtg.md) funktioniert auch auf Chipsatz-Bildschirmen. Der Kachelsatz wird einmal in eine Bitmap
im Chip-RAM umgerechnet (240 KB bei 8 Ebenen, 120 KB bei 4), angelegt als „Freund“ der Interleaved-Bildschirm-Bitmap,
sodass ein Blit alle Ebenen einer Kachel kopiert.

Welcher Weg gewinnt, hängt von CPU und Chip-Bus ab. Deshalb misst `BLIT=auto` auf einem Chipsatz-Bildschirm die Wege
nacheinander, jeden für 100 Bilder mit mindestens 3000 geänderten Feldern:

1. den Atlas (mit unserer C2P für die übrigen Felder),
2. unsere C2P mit 16 Pixeln,
3. auf einem 68040/060 ohne Tooltype `C2P`: unsere C2P mit 32 Pixeln,
4. `WriteChunkyPixels`.

Es behält den schnellsten; gewinnt der Atlas, gehen die Felder, die er nicht kopieren kann, über den schnellsten der
übrigen Wege. Ohne Chip-RAM für den Atlas werden die übrigen Wege trotzdem verglichen. Das Log zeigt das Ergebnis, zum
Beispiel auf dem echten A2000:

```
blit auto: atlas 437.9 us/cell (14293 cells, 100 frames), c2p 198.6 us/cell (7249 cells, 100 frames), WriteChunkyPixels 220.9 us/cell (3620 cells, 100 frames), using c2p
```

Auf dem echten A2000 hat das Spiel danach ein Bild in 12,7 ms übertragen (0,85 ms pro KB) statt in 31-38 ms mit
`WriteChunkyPixels` (1,2-1,4 ms pro KB), 25 statt 9-15 Bilder pro Sekunde.

`BLIT=atlas`, `BLIT=wpa` (unsere C2P) und `BLIT=wcp` wählen von Hand.

## Ergebnisse im Spiel

Die Kalibrierung des Spiels auf echter Hardware, ECS mit 16 Farben, 640x512, Haight, laufende Stadt (Mikrosekunden pro
geändertem Feld, der gewählte Weg fett):

| Rechner | Atlas | C2P 16 | C2P 32 | `WriteChunkyPixels` | Bilder pro Sekunde danach |
|---|---|---|---|---|---|
| A2000, 68060 50 MHz | 451 | **233** | 283 | 378 | 28-40 |
| A500, 68030 40 MHz | **850** | 1151 | (auf dem 68030 nicht gemessen) | 1115 | etwa 3 |

Auf dem A500 hat der Blitter mit dem Atlas gewonnen, und die übrigen Felder gingen über `WriteChunkyPixels`, das dort im
Spiel etwas schneller war als unsere C2P (anders als in C2PBench). Deshalb misst das Spiel, statt einen Weg für alle
Rechner festzulegen. Die A500-Zahlen stammen von vor der angepassten Kachelanimation ([timing.md](timing.md)); seitdem
zeichnet er weniger Felder pro Bild.

Bilder, in denen ein offenes Menü oder ein Requester das Zeichnen aufgehalten hat, zählen bei der Kalibrierung nicht mit:
Auf dem A2000 hatte so eine Phase einmal 1460 µs pro Feld für den 32-Pixel-Weg ergeben, etwa das Sechsfache des echten
Werts.

Geprüft mit `scrollcheck`: Der Bildschirm stimmt Pixel für Pixel mit dem Bildpuffer überein, und ein gescrolltes Bild
stimmt mit einem vollständigen Neuzeichnen überein, auf AGA und ECS, mit 16- und 32-Pixel-Schritten. `C2PBench` prüft
seine Umrechnung auf jedem Rechner, auf dem es läuft, auf dieselbe Weise (0 falsche Pixel auf dem A500 und dem A2000).

## Nächste Schritte

- Einen 68040/060 mit 32-Bit-Chip-Bus (A3000 oder A4000) und einen AGA-Rechner mit 8 Ebenen auf echter Hardware messen.
- Eine Assembler-Schleife für den 68020/030, die in den 256-Byte-Befehlscache passt.
- Das Malen in den Bildpuffer (`render` im Log) kostet jetzt etwa so viel wie das Übertragen des Bildes.

[English version](../en/chipset.md)
