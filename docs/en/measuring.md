# Measuring

Every number in these pages comes from one of the ways below. A change counts as an improvement only when it is
measured before and after in the same way on the same machine.

## Cycle-exact emulation

Real hardware is the final judge, but it is slow to iterate on. Most measurements were made in FS-UAE on Linux with a
**cycle-exact** 68030 at 25 MHz (an A3000 or an A4000). Two things about FS-UAE matter:

- It honours a CPU frequency (`uae_cpu_frequency`) only in cycle-exact mode. Without it, the CPU runs "about real
  speed", and timings say little.
- Cycle-exact mode is silently switched off when the 68030 MMU is emulated. The test machines therefore have no MMU.

With these settings a small benchmark gave realistic A3000 numbers: `add.l` 11 million per second, fast RAM read
15.7 MB/s, chip RAM 6.6 MB/s. FS-UAE has no exact timing for the 68040 and 68060 (no caches or pipelines), so results
for those CPUs come from real hardware: an A2000 with a 68060 at 50 MHz.

**Emulators disagree where the chip bus matters.** `WriteChunkyPixels` took 150 µs per cell (in whole rows) in WinUAE on
an A3000 with its 32 bit chip bus, 757 µs in FS-UAE on an A4000, and 639 µs on a real A500 with a 68030 at 40 MHz. Each
emulated a different machine, and timings that depend on the chip bus or on the 68020/030 caches can differ a lot
between emulators. The final numbers in [chipset.md](chipset.md) come from real hardware.

[`tools/bench/fsuae_run.sh`](../../tools/bench/fsuae_run.sh) boots a copy of an AmigaOS 3.2 system disk in FS-UAE, puts the
game drawer of the last build on a drive `MTest:`, runs AmigaDOS commands and waits until they are done:

```bash
tools/bench/fsuae_run.sh a4000 'micropolis cities/haight.cty debug size=640x480 quit=20
copy micropolis.log MTest:r/haight.log'
```

Machines: `a3000` (68030, ECS, Picasso IV), `a4000` (68030, AGA), `a1200` (68020 at 14 MHz, AGA), `a3000-060` (68060,
not cycle-exact). The results land in `out/fsuae/mt/r/`. The script never writes to the original disk image.

## Timing inside the program

Times are taken with `ReadEClock()` of the timer.device (about 709 kHz on a PAL machine). `gettimeofday()` of the C
library is too coarse on some systems for steps of a few milliseconds.

## The `DEBUG` log

With the tooltype `DEBUG` (or the argument `debug`) the game writes `micropolis.log` next to the program. The lines
that matter for speed:

| Line | Meaning |
|---|---|
| `perf: 200 frames, render R us/frame, T tiles/frame, K KB blit/frame; S sim steps, U us/step` | every 200 pictures: time to draw the changed tiles into the frame buffer, and simulation time |
| `perf: blit=... present P us/frame, B blits/frame (A atlas), ...` | time to send the changes to the screen, number of blits, how many tiles the card or the blitter copied itself |
| `perf: N s: F frames/s, L loops/s, ...` | pictures and passes of the main loop per second |
| `long step: M ms, phase P, cycle C` | a single simulation step that took longer than 80 ms, and which of the 16 phases it was |
| `blit auto: atlas X us/cell, wpa Y us/cell: using ...` | the result of the drawing calibration (see [rtg.md](rtg.md)) |
| `blit: chipset auto, merge 0, c2p 16 pixels` | how the picture reaches the screen (see [chipset.md](chipset.md)) |

## Test options

The game takes test options on the command line, after the city and `debug`:

```bash
micropolis cities/haight.cty debug size=640x480 speed=3 quit=30 scroll=20 scrollcheck
```

| Option | What it does |
|---|---|
| `size=WxH`, `depth=N` | screen size and depth without the mode requester (`depth=4` or `8` gives a chipset screen) |
| `blit=auto\|atlas\|wpa\|p96\|chunky\|wcp`, `c2p=16\|32`, `merge=N` | how the picture reaches the screen, as the tooltypes |
| `speed=0..4` | pause, turtle, slow, medium, fast |
| `quit=N` | leave after about N seconds (checks the clean shutdown, too) |
| `scroll=N` | scroll N tiles right and down, log the time per step (blit, buffer copy, whole picture) |
| `scrollback` | the scroll test goes left and up |
| `scrollcheck` | after the scroll test, read the screen back, redraw everything and compare pixel for pixel; on chipset screens also compare the screen with the frame buffer |
| `dump=PATH` | write the frame buffer, the panel buffer and the palette at exit |
| `load=SECONDS,FILE` | load a city after that many seconds, without the file requester |
| `vblwait` | wait for the vertical blank after every pass, as up to 0.8.19 |

## Is a change bit-identical?

The simulation seeds its random numbers from the clock while a city loads, so two runs normally differ. For tests both
the Amiga program `headless` and the native PC build `headless_native` take a fixed clock and seed:

```bash
headless cities/kobe.cty 480 hash 777 quiet       # on the Amiga: 480 steps (10 game years), timed
```

After every step they print hashes of all the simulation's tables (map, power, population density, traffic, pollution,
crime, land value, history, funds; see [`tools/native/statehash.h`](../../tools/native/statehash.h)). The Amiga build and
the native build give identical hashes.

[`tools/bench/core_compare.sh`](../../tools/bench/core_compare.sh) builds the core natively twice, from a git revision and
from the working tree, and compares every city with several seeds:

```bash
tools/bench/core_compare.sh v0.8.20 480        # 25 cities x 6 seeds x 10 game years
tools/bench/core_compare.sh v0.8.18 48 777     # against an older version
```

For the second call the output looks like this (0.8.19 fixed the traffic density, so the traffic table `trf` differs
first):

```
DIFFERENT: yokohama.cty seed 777, first at step S000: trf
v0.8.18 against the working tree, 48 steps: 0 runs identical, 25 different
```

A rewrite is accepted only with "0 different" over all cities, 6 seeds and 10 game years. For code that only runs in
rare situations (the power scan stopping early when there is too little power), random maps are added.

[`tools/test/core_parity.py`](../../tools/test/core_parity.py) compares the Amiga build with the native build in the same
way.

## Pixel checks

A faster drawing path must show exactly the same picture. `scrollcheck` reads the screen back
(`p96ReadPixelArray` on Picasso96, `ReadPixelArray8` on chipset screens; cybergraphics `ReadPixelArray` returned only zeros
on our test setup) and compares it with a full redraw and with the frame buffer. `c2pbench` checks its conversion with
`ReadPixelArray8` as well.

[Deutsche Fassung](../de/measuring.md)
