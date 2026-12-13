# Zeichnen auf Grafikkarten (RTG)

## Ein Bildpuffer, nur geänderte Felder

Das ganze Bild (Karte, Werkzeugleiste, Statuszeile, Nachfrage-Anzeige) wird in einen Puffer im Fast-RAM gemalt, mit
einem Byte pro Pixel: der Palettennummer. Text kommt aus einer eingebauten 8x8-Schrift in denselben Puffer. So sieht das
Bild auf jeder Farbtiefe gleich aus, und nichts hängt von Stiften oder der Systemschrift ab.

Der Kartenausschnitt ist ein Raster aus 16x16-Feldern. Für jedes Feld merkt sich das Spiel, welche Kachel es zuletzt
zeigte und ob ein Fahrzeug, der Cursor oder Kreide darauf lag. Nur Felder, deren Inhalt sich geändert hat, werden gemalt
und zum Bildschirm geschickt. Bei laufender Stadt sind das typisch 100 bis 200 der 868 Felder bei 640x480 (31 x 28).

Wie die Felder auf den Bildschirm kommen:

| Bildschirm | Aufruf |
|---|---|
| 8 Bit (Palette) | `WritePixelArray` (cybergraphics, `RECTFMT_LUT8`); wahlweise `p96WritePixelArray` oder `WriteChunkyPixels` |
| 15/16/24/32 Bit | `WriteLUTPixelArray` mit einer Farbtabelle aus der Palette |
| AGA, ECS | siehe [chipset.md](chipset.md) |

## Was ein Blit kostet

Auf dem A2000 mit 68060 und ZZ9000 im Zorro-II-Steckplatz ergab die Aufteilung der Bildzeit in „pro Aufruf“ und „pro
Pixel“ im Log:

- **etwa 0,55 µs pro Pixel** über den Zorro-II-Bus (8-Bit-Bildschirm), gleich für `WritePixelArray`,
  `p96WritePixelArray` und `WriteChunkyPixels`;
- **etwa 70 µs pro Aufruf**.

Ein 16x16-Feld kostet also etwa 140 µs Buszeit plus den Aufruf. Eine erste Auswertung der Daten deutete auf etwa 300 µs
pro Aufruf; erst ein zweites Log, das Pixel und Aufrufe trennte, zeigte, dass der Bus überwiegt. Die Lehre: zuerst die
Bytes über den Bus verringern.

**Felder zu Rechtecken zusammenfassen.** Zusammenhängende geänderte Felder einer Zeile gehen als ein Rechteck hinaus, und
ein solches Stück wird mit dem darüber verbunden, wenn es dieselben Spalten hat. Der Tooltype `MERGE=n` erlaubt bis zu n
unveränderte Felder in einem Rechteck, um einen Blit zu sparen. Auf diesem Rechner kostet ein unverändertes Feld doppelt
so viel, wie der gesparte Aufruf bringt, deshalb ist der Standard 0: nur Rechtecke aus geänderten Feldern.

## Der Kachelsatz im Speicher der Karte

Ein Feld, das nur seine Kachel zeigt (kein Fahrzeug, kein Cursor, keine Brandung), muss gar nicht über den Bus. Beim
Start kopiert das Spiel den ganzen Kachelsatz (960 Kacheln, 240x1024 Pixel) in eine Bitmap im Speicher der Karte, den
**Atlas**. Ein solches Feld kopiert dann die Karte selbst mit `BltBitMapRastPort`. Etwa drei Viertel der geänderten
Felder sind auf diese Weise „nackt“.

Auf dem 68060 mit der ZZ9000 ist ein Bild damit in **8-10 ms statt 13-15 ms** auf dem Bildschirm.

Bei einer langsamen CPU ist es umgekehrt: Jedes `BltBitMapRastPort` kostet etwa 0,5 ms CPU-Zeit in der graphics.library
und im Treiber. Ein A3000 mit 68030 und Picasso IV (FS-UAE in echter Geschwindigkeit) brauchte mit dem Atlas 36-69 ms pro
Bild und mit `WritePixelArray` 15-18 ms.

## Wahl zur Laufzeit: `BLIT=auto`

Da keiner der Wege überall gewinnt, misst das Spiel. In den ersten Sekunden schickt es das Bild mit dem Atlas, danach ohne
ihn, und behält den schnelleren Weg (`blit auto: atlas X us/cell, wpa Y us/cell: using ...` im Log). Jede Phase dauert,
bis 100 Bilder mit zusammen mindestens 3000 geänderten Feldern gesendet sind. Bilder mit mehr als 600 geänderten Feldern
(vollständiges Neuzeichnen, Scrollen) zählen nicht, weil sie nicht typisch sind.

Diese Grenze lag zuerst bei 200, und die Kalibrierung wurde bei Städten mit vielen animierten Kacheln nie fertig: Jedes
Bild hatte etwa 230 geänderte Felder. Die Kachelanimation bekam einen eigenen, ruhigeren Takt (siehe
[timing.md](timing.md)), und die Grenze wurde auf 600 angehoben.

Auf RTG sendet eine dritte Phase mit `WritePixelArray` ein Rechteck pro Bild (`MERGE=40`: die unveränderten Felder
zwischen den geänderten gehen mit). Das gewinnt, wo ein Aufruf viel und ein Pixel wenig kostet. Die IndiECS am A500
(68030/40, 768x576, 8 Bit) braucht etwa 700 us pro Aufruf, aber nur 65-73 ns pro Pixel: ein Rechteck kostete dort 157 us
pro geändertem Feld statt 500-765 us Feld für Feld. Dabei muss der Bildpuffer jeden Scrollschritt mitmachen (siehe unten),
+20 ms pro Schritt bei 640x480 auf einem emulierten 68030/25; deshalb nimmt das Spiel diesen Weg nur, wenn er höchstens
die halbe Zeit pro Feld des besten anderen Wegs braucht. Ein Tooltype `MERGE=` lässt diese Phase weg.

Die Tooltypes `BLIT=atlas` und `BLIT=wpa` wählen von Hand. Hat die Karte keinen Platz für den Atlas, legt Picasso96 die
Bitmap womöglich ins Fast-RAM; dann bringt sie nichts, und das Log sagt, wo sie liegt.

## Picasso96-Einstellung: AsyncBlits

Mit der Picasso96-Einstellung **AsyncBlits** (Umgebungsvariable `ENVARC:Picasso96/AsyncBlits` auf `Yes`, oder in
P96Prefs) wartet die CPU nicht mehr auf das Ende jedes Blits der Karte. Auf dem A2000 mit 68060 und ZZ9000 (dieselbe
Stadt, dasselbe Tempo):

| | Atlas, pro Feld | Bilder pro Sekunde |
|---|---|---|
| ohne AsyncBlits | 149 µs | 40-52 |
| mit AsyncBlits | 123 µs | 49-62 |

Das sind etwa 15-20 % umsonst. Die Kalibrierung hat beide Male den Atlas gewählt.

## Die Indivision ECS V4 im RTG-Modus

Die Indivision ECS V4 (anstelle von Denise, mit eigenem Bildspeicher) ist eine Grafikkarte besonderer Art: Die CPU malt
das Bild in eine Kopie im Fast-RAM, und die Änderungen werden danach zur Karte übertragen. Seit Picasso96 3.6.0 und der
Firmware mit 2D-Beschleunigung (20250903) hat die Karte einen Blitter, das Log meldet den Kachelatlas aber weiterhin als
„NOT in the card's memory“. Gemessen auf einem A500 mit 68030 und 40 MHz (Haight, laufende Stadt):

| | pro Feld | Bilder pro Sekunde |
|---|---|---|
| 8 Bit, AsyncBlits | WritePixelArray 530 µs, Atlas 1180 µs | 8-13 |
| 8 Bit, AsyncBlits, „Planes2Fast“ und „Emulate Blitter“ | WritePixelArray 546 µs, Atlas 1163 µs | gleich |
| 16 Bit (Hicolor) | WritePixelArray 915 µs, Atlas 1825 µs | 4-7 |
| ein Scroll-Schritt, 8 Bit, ohne / mit AsyncBlits | 196 / 168 ms | |

- **Einen 8-Bit-Modus wählen**: 16 Bit überträgt doppelt so viele Daten und braucht fast doppelt so lange.
- **AsyncBlits** hilft auch hier: Ein Scroll-Schritt dauert 168 statt 196 ms.
- Die Kalibrierung lässt den Atlas auf dieser Karte zu Recht weg.
- Ein Scroll-Schritt dauert trotzdem etwa 0,2 s: Das Verschieben kostet etwa 28 ms, der Rest ist die Übertragung des
  ganzen Ausschnitts zur Karte. Das liegt an der Karte; da das Tempo der Scroll-Tasten in Zeit gezählt wird, rückt die
  Karte trotzdem mehrere Felder pro Bild weiter.

## Scrollen

Ein Scroll-Schritt um bis zu 6 Felder verschiebt den sichtbaren Teil der Karte innerhalb des Bildschirms mit `ClipBlit`
(das macht die Karte) und zeichnet nur die neu sichtbare Zeile oder Spalte. Solange ein Fenster über der Karte liegt,
wird stattdessen der ganze Ausschnitt neu gezeichnet.

Bis 0.8.19 hat jeder Schritt auch das Bild im Bildpuffer im Fast-RAM verschoben: 377 KB bei 800x600, etwa die Hälfte des
Schritts auf einem 68030. Diese Kopie wird nur gebraucht, wenn unveränderte Felder mitgeschickt werden können
(`MERGE` > 0), weil der Puffer dann überall mit dem Bildschirm übereinstimmen muss. Ohne sie braucht ein emulierter 68030
mit 25 MHz **45 statt 85 ms pro Schritt bei 800x600, 33 statt 58 ms bei 640x480**.

Die Testoption `scrollcheck` belegt, dass nichts verloren geht: Nach dem Scroll-Test liest sie den Bildschirm zurück,
zeichnet alles neu und vergleicht. Ergebnis: 0 abweichende Pixel bei 800x600 und 640x480, in allen vier Richtungen.
(`ReadPixelArray` von cybergraphics lieferte in unserem Aufbau nur Nullen, deshalb liest die Prüfung mit
`p96ReadPixelArray`.)

Tasten und die Maus am Rand scrollen auf dieselbe Weise, und das Tempo wird in Zeit gezählt, nicht in Bildern: nach 0,3 s
8 Felder pro Sekunde, nach 0,9 s 16, nach 1,8 s 40. Ein langsamer Rechner bewegt mehrere Felder in einem Bild (höchstens 6,
so viel kann ein Schritt auf dem Bildschirm verschieben) und kommt so schnell voran wie ein schneller. In 0.8.20 zählten
die Stufen Bilder, und ein A500 mit 68030 und 40 MHz, der bei laufender Stadt etwa 8 Bilder pro Sekunde schafft (ein
Scroll-Schritt kostet ihn etwa 0,2 s), scrollte anfangs nur 2 Felder pro Sekunde.

## Kleinere Dinge

- Fährt die Maus über die Werkzeugbilder, wird nur die Beschriftung mit Name und Preis (40 Pixelzeilen) gesendet, nicht
  die ganze Leiste: 3,5 statt 6,5 ms pro Bild auf einem emulierten 68030.
- Die Brandung an den Küsten wird aus einer Liste der Pixel gemalt, die sie berühren kann, und jedes ihrer Bilder wird
  einmal erzeugt und dann kopiert: etwa 2 statt 10 ms pro Bild mit eingeschalteter Animation.
- Brandung und Wind stehen still, solange der Ausschnitt scrollt, und laufen kurz danach weiter.

## Was noch bleibt

Das Malen der geänderten Felder in den Bildpuffer kostet auf einem 68030 mit 25 MHz etwa 15 ms pro Bild plus etwa
0,13 ms pro geändertem Feld (der Wert `render` im Log), auf RTG- und Chipsatz-Bildschirmen gleichermaßen. Das ist das
Nächste, was wir uns ansehen.

[English version](../en/rtg.md)
