# How Micropolis for AmigaOS was made fast

Micropolis is the open-source SimCity. Its simulation was written for Unix workstations, and its pictures were drawn by
X11. This port runs it on a classic Amiga, from a 68020 with the ECS or AGA chipset up to a 68060 with a graphics card. These
pages describe what we measured on those machines, what we changed, and how each change was checked.

They are written for other Amiga developers. Most of the techniques apply to any program that draws a tile map, runs a
simulation in the background, or has to keep its results identical while the code gets faster.

| Page | What it covers |
|---|---|
| [measuring.md](measuring.md) | How we measure: cycle-exact emulation, the E clock, the `DEBUG` log, test options, and the hash runs that prove a change is bit-identical |
| [simulation.md](simulation.md) | The simulation core: rewrites of its hot paths with bit-identical results, compiler findings |
| [core-faults.md](core-faults.md) | Five faults in the original simulation code: symptom, cause, fix, effect on the game, and how they were found |
| [timing.md](timing.md) | The game clock: a fixed 40 Hz rate from the timer.device, catching up when the machine is slow, vehicles that glide between steps |
| [rtg.md](rtg.md) | Drawing on graphics cards: only changed tiles, a tile set in the card's memory, choosing the faster way at run time, scrolling |
| [chipset.md](chipset.md) | Drawing on AGA and ECS: interleaved bitmaps against colour flicker, an own chunky-to-planar conversion, the blitter, the choice by CPU |

## The rules we kept

- **Measure first.** Every change starts with a number from a real machine or a cycle-exact emulator, and ends with one.
  Several ideas that looked good were slower in practice, and these pages say so.
- **The simulation must not change by accident.** A faster version of a function must give exactly the same results as
  the original. The originals stay in the source behind a `-DNO_FAST_...` switch, and a script compares both over all
  cities. A change that alters the game is a separate decision and is written down as such
  ([CHANGELOG.md](../../CHANGELOG.md), [PORTING.md](../../PORTING.md)).
- **Stay system-friendly.** No hardware banging. Drawing goes through graphics.library or respects the layers of the
  windows, so menus, requesters and other screens keep working.
- **Let the machine choose.** Where the best way depends on the hardware (CPU, bus, graphics card), the program measures
  or checks at run time, and a tooltype can override the choice.

## The machines

| Machine | Used for |
|---|---|
| A2000, 68060 at 50 MHz, ZZ9000 graphics card in a Zorro II slot | real hardware, RTG and ECS |
| A500, 68030 at 40 MHz, Indivision ECS V4 (RTG) | real hardware, ECS and a slow 16 bit chip bus |
| WinUAE, 68030 with Picasso II | close to a typical accelerated A3000/A4000 |
| WinUAE, cycle-exact 68030: A3000 with ECS, AGA machine at 50 MHz | chipset comparisons |
| FS-UAE, A3000 68030 at 25 MHz, cycle-exact, Picasso IV or ECS | most timings in these pages |
| FS-UAE, A4000 68030 at 25 MHz, cycle-exact, AGA | chipset tests (emulators disagree on chip bus timings, see [measuring.md](measuring.md)) |
| FS-UAE, A1200 68020 at 14 MHz, cycle-exact, AGA | the smallest target |

The tools are in [tools/bench/](../../tools/bench/): `core_compare.sh` (bit-identical check of the core), `fsuae_run.sh`
(runs commands in FS-UAE and waits for them), and `c2pbench.c` with `C2PBench.script` (costs of drawing on a chipset
screen, all variants in one run on a real Amiga).

[Deutsche Fassung](../de/README.md)
