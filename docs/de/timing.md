# Der Spieltakt

## Das Problem

Bis 0.8.19 hing das Tempo der Stadt vom Bildschirm ab. Die Hauptschleife wartete auf den vertikalen Strahlrücklauf, und
die Simulation lief bei jedem 12., 4. oder bei jedem Durchlauf (langsam, mittel, schnell). Das Tempo war deshalb auf
einem 50-Hz-PAL-Bildschirm, einem 60-Hz-NTSC-Bildschirm und einer Grafikkarte verschieden, und „langsam“ brauchte etwa
13 Minuten pro Spieljahr.

Die ursprüngliche X11-Fassung ruft die Simulation aus einem 25-ms-Zeitgeber auf: 40-mal pro Sekunde, unabhängig vom
Bildschirm. Der Kern bremst die langsameren Stufen selbst (er rechnet bei „langsam“ nur bei jedem 5. Aufruf einen Schritt,
bei „mittel“ bei jedem 3.).

## Fester 40-Hz-Takt aus dem timer.device

Seit 0.8.20 liest das Spiel bei jedem Durchlauf der Hauptschleife die E-Clock des timer.device (`ReadEClock()`, etwa
709 kHz auf PAL-Rechnern). Es rechnet aus, wie viele 25-ms-Takte vergangen sind, und schuldet der Simulation so viele
Aufrufe von `sim_loop()`.

Die Tempostufen geben an, welcher Anteil dieser Aufrufe einen Simulationsschritt rechnet (von 400 Aufrufen: 0 Pause,
64 Schildkröte, 320 langsam, 384 mittel und schnell; danach greift die eigene Bremse des Kerns). Ziele pro Spieljahr:

| Tempo | Spieljahr | Spielmonat |
|---|---|---|
| Schildkröte | 10 min | 50 s |
| Langsam | 120 s | 10 s |
| Mittel | 60 s | 5 s |
| Schnell | 20 s | 1,67 s |

Die Schildkröte ist die langsame Stufe des Kerns mit einem zusätzlichen Teiler in der Oberfläche. Sie kam für Ausstellungen
und Clubtreffen dazu, wo eine Stadt den ganzen Tag läuft.

Das Spiel hat ein eigenes `TimerBase` (`#define TimerBase mp_timer_base` in `main.c`), weil die C-Bibliothek ihr eigenes
führt.

## Aufholen, und wann nicht

Ein Rechner, der langsam zeichnet, schafft weniger Durchläufe pro Sekunde, als der Takt verlangt. Die geschuldeten
Aufrufe werden als Rückstand (`sim_due`) gemerkt und in den nächsten Durchläufen nachgeholt, mit einem Budget von 60 ms
Simulationszeit pro Bild, damit sich das Bild noch bewegt.

Eine erste Fassung hat alles verworfen, was nicht ins Budget passte. Ein teurer Schritt (eine große Auswertung) kostete
dann alle Aufrufe dahinter, und langsam und mittel liefen auf einem 68030 20 % zu langsam. Jetzt wird der Rückstand ins
nächste Bild mitgenommen, bis zu 12 Aufrufe (0,3 s). Ein Rechner, der mehr als 0,3 s zurückliegt, kommt ohnehin nicht
mit; er läuft so schnell er kann, statt Arbeit anzuhäufen.

Gemessen: Ein A2000 mit 68060 und ZZ9000 erreicht alle Stufen genau (10,0 / 5,0 / 1,67 s pro Spielmonat). Ein 68030 mit
25 MHz und Picasso II (WinUAE) erreicht langsam und mittel und bei schnell etwa 22 s pro Spieljahr.

## Fahrzeuge und animierte Kacheln

Bei 40 Schritten pro Sekunde fuhren Züge, Autos, Flugzeuge und der Hubschrauber zu schnell. Sie bewegen sich jetzt in
einem eigenen Takt: 20 Schritte pro Sekunde auf jeder Stufe (`OBJ_HZ`). Zwischen zwei Schritten setzt das Bild jedes
Fahrzeug zwischen alte und neue Position (`glide_pos()`), so bewegen sie sich auch dann ruhig, wenn mehr als 20 Bilder
pro Sekunde gezeichnet werden.

Die animierten Kacheln (Verkehr auf den Straßen, Rauch, Wasser) schalten 12-mal pro Sekunde weiter (`TILE_HZ`). Bei 20
sah der Verkehr aus wie „sprintende Ameisen“.

Auf einem langsamen Rechner ist das zu viel: Bei nur wenigen Bildern pro Sekunde ist fast jede animierte Kachel in jedem
Bild anders, und ihr Übertragen ist der größte Teil der Arbeit (ein A500 mit 68030 auf einem ECS-Bildschirm änderte etwa
170 Felder pro Bild, ein A2000 mit 68060 etwa 40). Deshalb liegt zwischen zwei Kachelschritten mindestens die doppelte
Zeit des letzten Bildes. Schnelle Rechner behalten ihre 12 Schritte; ein emulierter A3000 (68030, 25 MHz) auf einem
ECS-Bildschirm zeichnet etwa ein Viertel weniger Felder pro Bild und schafft 5,2 statt 3,6 Bilder pro Sekunde. Den Layer
des Fensters nur einmal pro Bild statt einmal pro Rechteck zu sperren, haben wir auch probiert: etwa 4 %, im Rauschen,
deshalb nicht übernommen.

## Der vertikale Strahlrücklauf

Die Hauptschleife wartete früher nach jedem Durchlauf auf den nächsten Strahlrücklauf. Ein Durchlauf, der länger als ein
Videobild dauerte, verpasste diesen Rücklauf und wartete auf den übernächsten, sodass jeder volle Durchlauf zwei Bilder
dauerte. Jetzt wartet sie nur noch, wenn der Durchlauf schneller als ein Bild war, und nie zweimal hintereinander, damit
andere Tasks noch Rechenzeit bekommen. Die Testoption `vblwait` stellt das alte Verhalten wieder her. Da das Tempo jetzt
aus dem timer.device kommt, gibt das mehr Bilder, ohne das Tempo der Stadt zu ändern (emulierter 68030 bei 800x600: 10
statt 9 pro Sekunde).

[English version](../en/timing.md)
