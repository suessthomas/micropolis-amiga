# Drawing on AGA and ECS

Since 0.8.9 the game also runs without a graphics card. AGA screens show all 256 colours. On OCS/ECS (16 colours in
hires) the game's colours are mapped to a fixed palette of 16, chosen at the start from the colours the tile art uses
most. The picture is drawn into the same one-byte-per-pixel frame buffer as on RTG ([rtg.md](rtg.md)), so the chipset
screen needs a chunky-to-planar conversion (c2p): each pixel's 8 (or 4) bits go to 8 (or 4) separate bitplanes.

Up to 0.8.20 that was `WriteChunkyPixels()` of graphics.library (V40, Kickstart 3.1).

## Colour flicker while scrolling (issue #45)

On real hardware and in WinUAE the map showed wrong colours while it scrolled, most visible along the roads. Two earlier
attempts did not help: waiting for the blitter before the CPU writes new tiles (0.8.10), and moving the picture with
the CPU instead of the blitter (0.8.11, slower and jerkier, taken back in 0.8.12).

A video from WinUAE (AGA, 50 frames per second) showed the cause. In every frame of a scroll movement the **whole map**
was full of wrong colours, not only the roads. A normal bitmap keeps each plane in its own block of memory, so `ClipBlit`
moves plane 0 completely, then plane 1, and so on up to plane 7. For 8 planes of 496x448 pixels that takes longer than a
video frame. Meanwhile the display shows some planes already moved and others not, which gives mixed colours. While
scrolling the next step comes before the last one is done, so the picture never looks right.

**The fix is one tag:** `SA_Interleaved, TRUE` for chipset screens. An interleaved bitmap keeps line 0 of all planes,
then line 1 of all planes, and so on. One blit then moves all planes of a line together. At most a short tear between
the moved and the not yet moved part remains, but the colours are always right. The speed is the same (A3000 ECS,
640x512, 16 colours: 76 ms per scroll step either way). The log says `bitmap: interleaved`.

A second video after the change showed correct colours in all scroll frames, with an occasional tear for one frame.
Double buffering would remove the tear too, but is much more work with Intuition windows and menus on the same screen.

## What the conversion costs

[`tools/bench/c2pbench.c`](../../tools/bench/c2pbench.c) opens a 640x512 chipset screen with a backdrop window, like the
game, and times the ways a 16x16 cell can reach the bitplanes. It is in the release archive as `Tools/C2PBench`;
`Execute Tools/C2PBench.script` in the Micropolis drawer runs it with 4 and 8 planes, interleaved and not, and writes all
results with the CPU, Kickstart and library versions into `RAM:C2PBench.txt`. It only measures chipset screens: on a
machine with a graphics card it refuses the card's modes.

**Real hardware**, ECS with 4 planes (16 colours), interleaved, AmigaOS 3.2, microseconds per cell:

| Way | A500, 68030 40 MHz | A2000, 68060 50 MHz |
|---|---|---|
| `WriteChunkyPixels`, one cell per call | 953 | 310 |
| `WriteChunkyPixels`, a whole row of cells | 639 | 127 |
| `WriteChunkyPixels`, whole view | 619 | 148 |
| blitter, `BltBitMap` straight into the bitmap | 497 | 293 |
| own c2p, 16 pixels, one cell | **409** | **182** |
| own c2p, 16 pixels, two cells side by side | 434 | 140 |
| own c2p, 16 pixels, whole view | 360 | 155 |
| own c2p, 32 pixels, whole view | 384 | 152 |
| copy fast RAM to chip RAM | 0.96 MB/s | 1.14 MB/s |

- On the A500 our c2p is 1.7 to 2.3 times as fast as `WriteChunkyPixels`, for single cells and large areas.
- On the A2000 it is 1.7 times as fast for single cells and the same for large areas. There the chip bus is the limit:
  at 1.14 MB/s the 128 bytes of a 4 plane cell alone take about 110 µs.

**Emulators** gave different pictures (microseconds per cell):

| Way | WinUAE A3000, 68030 25 MHz, ECS, 32 bit chip bus | WinUAE, 68030 50 MHz, AGA, 8 planes | FS-UAE A4000, 68030 25 MHz, AGA, 8 planes |
|---|---|---|---|
| `WriteChunkyPixels`, one cell | 487 | 646 | 1295 |
| `WriteChunkyPixels`, a whole row | 150 | 194 | 757 |
| own c2p, 16 pixels, one cell | 397 | 447 | 408 |
| own c2p, 16 pixels, whole view | 138 | 190 | 272 |
| own c2p, 32 pixels, whole view | 400 | 338 | 329 |
| copy fast RAM to chip RAM | 2.0 MB/s | 3.8 MB/s | 6.1 MB/s |

Our code costs about the same everywhere. `WriteChunkyPixels` varies by a factor of four: fast on the A3000 with its 32
bit chip bus, slow on the A500 with its 16 bit bus. The likely reason (not proven): `WriteChunkyPixels` makes more or
smaller chip RAM accesses than our code, which writes every plane word exactly once and never reads chip RAM. On a slow
bus with wait states that makes the difference. So the emulators were not wrong, they emulated different machines; what
counts is the machine the game runs on, and that is why the game measures (below).

## Our own c2p

[`src/amiga/c2p.h`](../../src/amiga/c2p.h) uses the merge network known from the demo scene. Four longs hold 16 pixels, one
byte each. A merge exchanges bit groups between two registers:

```c
#define C2P_M(a, b, s, m) do { ULONG t_ = (((a) >> (s)) ^ (b)) & (m); (b) ^= t_; (a) ^= t_ << (s); } while (0)
```

Ten merges with shifts of 8, 4, 16, 2 and 1 turn the four longs into eight 16-bit plane words: `a` then holds plane 7 in
its upper and plane 3 in its lower word, `b` planes 5 and 1, `c` 6 and 2, `d` 4 and 0. We did not take the order from a
book. A small Python script tried all orders of the five shifts and all pairings of the registers, simulated each on
labelled bits, and printed the sequences that give whole planes in pixel order. A second script checked the chosen one
numerically on thousands of random pixel blocks. In the game and in `c2pbench`, `ReadPixelArray8` confirms the result:
0 wrong pixels.

The 32 pixel version (eight longs, 20 merges in the classic order 16, 8, 4, 2, 1, one long write per plane) was found the
same way.

### Writing into the bitplanes safely

The conversion writes straight into the screen's bitmap. To stay system-friendly, `c2p_layer()` in `main.c` goes through
the window's layer, as graphics.library would:

- `LockLayerRom()` on the window's layer, so that no menu or window moves meanwhile;
- for each `ClipRect` of the layer that is not `obscured` (in the 3.2 NDK the field is called `obscured`, in older
  headers `lobs`), intersect it with the rectangle to draw;
- parts that start and end on a 16 pixel column go through our c2p; other parts (the edge of a panel window over the
  map) through `WriteChunkyPixels`, for that part only;
- `WaitBlit()` first, because a scroll blit or a tile blit may still be at work on the same memory.

Menus, requesters and panel windows on top stay intact. On 16 colour screens the pixels go through the palette mapping
table while they are loaded.

### Pitfalls we ran into

- **GCC did not inline the 16 pixel step.** The helper function was `static inline`, and GCC called it as a function
  for every 16 pixels, with its arguments on the stack. That made the conversion half as fast (FS-UAE: 498 instead of
  272 µs). `__attribute__((always_inline))` fixed it. Check the assembler output (`-S`) of hot loops.
- **One function for all variants was slower.** The loops are specialised for depth (8 or 4), the palette mapping and
  the width, so that no test runs per pixel. With all six variants inside one function, the register use of the 32 pixel
  loop spoiled the 16 pixel loop (427 instead of 272 µs). Each variant is now a function of its own.
- **The loop is bigger than the 68030's cache.** The inner loop of the 8 plane version compiles to 270 bytes, the row
  loop around it to 364 bytes; the 68020/030 instruction cache holds 256. The space goes to ten `andi.l` with 6 byte
  constants, a 16 bit exchange that GCC builds from 9 instructions where 5 would do, and pointers for 8 planes that do not
  fit into the address registers. An assembler loop with the masks in registers and one pointer for all planes of an
  interleaved bitmap should fit well below 256 bytes; how much that would bring on real hardware is open.

## 16 or 32 pixels

On paper the 32 pixel version is better: the same number of merges per pixel and half the writes to chip RAM. In
practice it lost or tied everywhere we measured: on the A500 (68030) 384 against 360 µs per cell in large areas and 484
against 409 for single cells, on the A2000 (68060, 16 bit chip bus) about equal in C2PBench and 283 against 233 µs in the game's own calibration, in WinUAE on an A3000 with a 32 bit chip
bus 400 against 138. It needs eight longs plus temporaries at once, and the 68k has eight data registers: GCC keeps some
on the stack. On a 16 bit chip bus a long write is two accesses anyway.

So **16 pixels is the default**. Only a 68040/060 with a 32 bit chip bus (an A3000 or A4000 with such a card) might gain
from 32, and nobody has measured that yet; there `BLIT=auto` measures both (below). The tooltype `C2P=16` or `C2P=32`
fixes the width, and `BLIT=wcp` brings back `WriteChunkyPixels`. The log shows the choice, e.g.
`blit: chipset auto, merge 0, c2p 16 pixels`.

## The tile set on the chipset, and choosing at run time

The atlas of [rtg.md](rtg.md) works on chipset screens too. The tile set is converted once into a bitmap in chip RAM
(240 KB for 8 planes, 120 KB for 4), allocated as a friend of the interleaved screen bitmap, so one blit copies all
planes of a tile.

Since which way wins depends on the CPU and the chip bus, `BLIT=auto` measures the ways on a chipset screen one after
the other, each for 100 frames with at least 3000 changed cells:

1. the atlas (with our c2p for the other cells),
2. our c2p with 16 pixels,
3. on a 68040/060 without a `C2P` tooltype: our c2p with 32 pixels,
4. `WriteChunkyPixels`.

It keeps the fastest; if the atlas wins, the cells it cannot copy go the fastest of the other ways. Without chip RAM for
the atlas the other ways are still compared. The log shows the result, for example on the real A2000:

```
blit auto: atlas 437.9 us/cell (14293 cells, 100 frames), c2p 198.6 us/cell (7249 cells, 100 frames), WriteChunkyPixels 220.9 us/cell (3620 cells, 100 frames), using c2p
```

On the real A2000 the game then sent a picture in 12.7 ms (0.85 ms per KB) instead of 31-38 ms with
`WriteChunkyPixels` (1.2-1.4 ms per KB), 25 instead of 9-15 pictures per second.

`BLIT=atlas`, `BLIT=wpa` (our c2p) and `BLIT=wcp` choose by hand.

## Results in the game

The calibration of the game on real hardware, ECS with 16 colours, 640x512, Haight, city running (microseconds per
changed cell, the chosen way in bold):

| Machine | atlas | c2p 16 | c2p 32 | `WriteChunkyPixels` | pictures per second afterwards |
|---|---|---|---|---|---|
| A2000, 68060 50 MHz | 451 | **233** | 283 | 378 | 28-40 |
| A500, 68030 40 MHz | **850** | 1151 | (not measured on a 68030) | 1115 | about 3 |

On the A500 the blitter copying tiles from the atlas won, and the other cells went through `WriteChunkyPixels`, which
was a little faster there than our c2p in the game (unlike in C2PBench). This is why the game measures instead of
choosing a way once for all machines. The A500 numbers are from before the tile animation adapted to slow machines
([timing.md](timing.md)); since then it draws fewer cells per picture.

Pictures in which an open menu or requester held up the drawing are left out of the calibration: on the A2000 such a
phase had once given 1460 µs per cell for the 32 pixel way, about six times the real value.

Checked with `scrollcheck`: the screen matches the frame buffer pixel for pixel, and a scrolled picture matches a full
redraw, on AGA and ECS, with 16 and 32 pixel steps. `C2PBench` checks its conversion the same way on every machine it
runs on (0 wrong pixels on the A500 and the A2000).

## Next steps

- Measure a 68040/060 with a 32 bit chip bus (A3000 or A4000), and an AGA machine with 8 planes, on real hardware.
- An assembler loop for the 68020/030 that fits into the 256 byte instruction cache.
- Drawing into the frame buffer (`render` in the log) now costs about as much as sending the picture.

[Deutsche Fassung](../de/chipset.md)
