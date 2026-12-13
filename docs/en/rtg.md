# Drawing on graphics cards (RTG)

## One frame buffer, only changed cells

The whole picture (map, tool palette, status line, demand display) is drawn into one buffer in fast RAM with one byte
per pixel: the palette index. Text comes from a built-in 8x8 font into the same buffer. So the picture looks the same on
every screen depth, and nothing depends on pens or the system font.

The map view is a grid of 16x16 cells. For each cell the game remembers which tile it showed last time and whether a
vehicle, the cursor or chalk lay on it. Only cells whose content changed are drawn and sent to the screen. With the city
running, that is typically 100 to 200 of the 868 cells at 640x480 (31 x 28).

How the cells reach the screen:

| Screen | Call |
|---|---|
| 8 bit (palette) | `WritePixelArray` (cybergraphics, `RECTFMT_LUT8`); optional `p96WritePixelArray` or `WriteChunkyPixels` |
| 15/16/24/32 bit | `WriteLUTPixelArray` with a colour table built from the palette |
| AGA, ECS | see [chipset.md](chipset.md) |

## What a blit costs

On the A2000 with a 68060 and a ZZ9000 in a Zorro II slot, splitting the frame time into "per call" and "per pixel" in
the log gave:

- **about 0.55 µs per pixel** over the Zorro II bus (8 bit screen), the same for `WritePixelArray`,
  `p96WritePixelArray` and `WriteChunkyPixels`;
- **about 70 µs per call**.

So a 16x16 cell costs about 140 µs of bus time plus the call. A first fit of the data suggested about 300 µs per call;
only a second log that separated pixels from calls showed that the bus dominates. The lesson: reduce bytes over the
bus first.

**Joining cells into rectangles.** Runs of changed cells in a row are sent as one rectangle, and a run joins the one above
it when it has the same columns. The tooltype `MERGE=n` lets a rectangle include up to n unchanged cells to save a blit.
On this machine an unchanged cell costs twice what the saved call brings, so the default is 0: rectangles of changed
cells only.

## The tile set in the card's memory

A cell that shows only its tile (no vehicle, cursor or surf on it) does not need to go over the bus at all. At the start
the game copies the whole tile set (960 tiles, 240x1024 pixels) into a bitmap in the card's memory, the **atlas**. Such a
cell is then copied by the card itself with `BltBitMapRastPort`. About three quarters of the changed cells are "bare"
like this.

On the 68060 with the ZZ9000 a frame reaches the screen in **8-10 ms instead of 13-15 ms**.

On a slow CPU it is the other way round: every `BltBitMapRastPort` costs about 0.5 ms of CPU time in graphics.library
and the driver. An A3000 with a 68030 and a Picasso IV (FS-UAE at real speed) took 36-69 ms per frame with the atlas and
15-18 ms with `WritePixelArray`.

## Choosing at run time: `BLIT=auto`

Since neither way wins everywhere, the game measures. For the first seconds it sends the picture with the atlas, then
without it, and keeps the faster way (`blit auto: atlas X us/cell, wpa Y us/cell: using ...` in the log). Each phase lasts
until 100 frames with together at least 3000 changed cells were sent. Frames with more than 600 changed cells (a full
redraw, scrolling) do not count, because they are not typical.

That limit was 200 at first, and the calibration never finished on cities with many animated tiles: every frame had
about 230 changed cells. Moving the tile animation to its own calmer clock (see [timing.md](timing.md)) and raising the
limit to 600 fixed it.

On RTG a third phase sends with `WritePixelArray` as one rectangle per picture (`MERGE=40`: the unchanged cells between
the changed ones go along). It wins where one call costs much and a pixel little. The IndiECS on an A500 (68030/40,
768x576, 8 bit) needs about 700 us per call but only 65-73 ns per pixel: one rectangle took 157 us per changed cell
there, against 500-765 us cell by cell. With it the frame buffer has to follow every scroll step (below), +20 ms a step
at 640x480 on an emulated 68030/25, so the game takes this way only when it needs at most half the time per cell of the
best other way. A `MERGE=` tooltype leaves this phase out.

The tooltypes `BLIT=atlas` and `BLIT=wpa` choose by hand. If the card has no room for the atlas, Picasso96 may keep the
bitmap in fast RAM; then it has no advantage, and the log says where it is.

## Picasso96 settings: AsyncBlits

With the Picasso96 setting **AsyncBlits** (the environment variable `ENVARC:Picasso96/AsyncBlits` set to `Yes`, or in
P96Prefs) the CPU no longer waits for each blit of the card to finish. On the A2000 with a 68060 and a ZZ9000 (same city,
same speed):

| | atlas, per cell | pictures per second |
|---|---|---|
| without AsyncBlits | 149 µs | 40-52 |
| with AsyncBlits | 123 µs | 49-62 |

That is about 15-20 % for nothing. The calibration chose the atlas both times.

## The Indivision ECS V4 in RTG mode

The Indivision ECS V4 (in place of Denise, with a frame buffer of its own) is a graphics card of a special kind: the
picture is drawn by the CPU into a copy in fast RAM, and the changes are then transferred to the board. Since Picasso96
3.6.0 and the firmware with 2D acceleration (20250903) the board has a blitter, but the log still shows the tile atlas
"NOT in the card's memory". Measured on an A500 with a 68030 at 40 MHz (Haight, city running):

| | per cell | pictures per second |
|---|---|---|
| 8 bit, AsyncBlits | WritePixelArray 530 µs, atlas 1180 µs | 8-13 |
| 8 bit, AsyncBlits, "Planes2Fast" and "Emulate Blitter" | WritePixelArray 546 µs, atlas 1163 µs | the same |
| 16 bit (hicolour) | WritePixelArray 915 µs, atlas 1825 µs | 4-7 |
| one scroll step, 8 bit, without / with AsyncBlits | 196 / 168 ms | |

- **Use an 8 bit mode**: 16 bit moves twice the data and costs almost twice the time.
- **AsyncBlits** helps here too: a scroll step takes 168 instead of 196 ms.
- The calibration rightly leaves the atlas out on this board.
- A scroll step still takes about 0.2 s: moving the picture costs about 28 ms, the rest is the transfer of the whole view
  to the board. That is the nature of the board; the speed of the scroll keys is counted in time, so the map still moves
  several cells per picture.

## Scrolling

A scroll step of up to 6 cells moves the visible part of the map inside the screen with `ClipBlit` (the card does it)
and draws only the newly exposed row or column. While a panel window lies over the map, the whole view is redrawn
instead.

Up to 0.8.19 every step also moved the picture in the frame buffer in fast RAM: 377 KB at 800x600, about half of the step
on a 68030. That copy is only needed when unchanged cells can be sent (`MERGE` > 0), because then the buffer must match
the screen everywhere. Without it, an emulated 68030 at 25 MHz needs **45 instead of 85 ms per step at 800x600, 33
instead of 58 ms at 640x480**.

The test option `scrollcheck` proves that nothing is lost: after the scroll test it reads the screen back, redraws
everything and compares. Result: 0 differing pixels at 800x600 and 640x480, in all four directions. (`ReadPixelArray`
of cybergraphics returned only zeros on our setup, so the check reads with `p96ReadPixelArray`.)

Keys and the mouse at the edge scroll the same way, and the speed is counted in time, not in pictures: after 0.3 s 8
cells per second, after 0.9 s 16, after 1.8 s 40. A slow machine moves several cells in one picture (at most 6, the most
a step can move on the screen) and gets there as fast as a quick one. In 0.8.20 the steps counted pictures, and an A500
with a 68030 at 40 MHz, which manages about 8 pictures per second while the city runs (a scroll step costs it about
0.2 s), scrolled only 2 cells per second at first.

## Smaller things

- When the mouse moves over the tool icons, only the label with name and price (40 pixel lines) is sent, not the whole
  palette: 6.5 to 3.5 ms per frame on an emulated 68030.
- The surf along the coasts is drawn from a list of the pixels it can touch, and each of its pictures is made once and
  then copied: about 10 to 2 ms per frame with the animation on.
- The surf and the wind stand still while the view scrolls and go on a moment after it stopped.

## What is left

Drawing the changed cells into the frame buffer costs about 15 ms per picture plus about 0.13 ms per changed cell on a
68030 at 25 MHz (the `render` value in the log), on RTG and chipset screens alike. That is the next thing to look at.

[Deutsche Fassung](../de/rtg.md)
