# The simulation core

The simulation is the original Micropolis C code from the late 1980s (`src/core`). It was written for 32-bit Unix
workstations with large caches. On a 68030 at 25 MHz a big city needed up to 0.6 s for some steps, and the picture stood
still meanwhile. The aim was to make it faster **without changing a single result**.

## Where the time goes

A simulation step (`SimFrame`) runs one of 16 phases. Phases 1 to 8 each scan an eighth of the map (`MapScan`), the
others run the periodic scans: power grid, pollution and land value, crime, population density, fire and police
coverage, and the city's evaluation.

A profile on a cycle-exact 68030 (headless build, Haight and Kobe) showed:

| Part | Share of the simulation time |
|---|---|
| `MapScan` (phases 1-8), about 40 ms per eighth of the map | about 85 % |
| `DoPowerScan` (power grid, phase 11) | 5-9 %, but up to 640 ms in one step |
| pollution/land value, crime, population density, fire | a few % each |

Inside `MapScan`, a native profile with call counts per eighth of the map (Haight) found about 850 calls of `SetZPower`,
300 of `DoRoad`, 1500 calls of the traffic search (`TryGo`, `RoadTest`, `GetFromMap`, `MoveMapSim`) and 400 random
numbers. Many small functions with few instructions each: the call overhead and the repeated address calculation
cost more than the work.

## How the hot paths were rewritten

The rewrites follow a few rules that apply to any old C code on the 68k:

- **Keep the order of everything that has side effects.** The simulation draws random numbers; one call more or less
  changes the whole future of the city. Every rewritten function makes the same `Rand()` calls in the same order, and
  writes the same fields in the same order.
- **Address the map by column, once.** `Map[x][y]` goes through a table of row pointers on every access. The fast
  versions fetch the column pointer once (`short *col = Map[x]`) and move along it, or keep a flat index that is moved
  by +1 / -1 / +WORLD_Y instead of being multiplied out.
- **Inline the small helpers.** `SetZPower()` and `DoRoad()` are written out in `MapScan`; the five functions of the
  traffic search are one loop in `TryDrive()` with the position in registers.
- **Remove edge tests with a border.** The power scan keeps its own state map with one byte per field and a border of
  "does not conduct" fields around it. A neighbour test is then one memory read, without checking the map edges.
- **Replace chains of comparisons with a table.** `PTLScan()` classified every field with a series of range tests
  (water, trees, road, rail, industry ...). Now a table of 1024 entries gives terrain, land value flag and pollution value
  in one lookup, and the four fields of a half-size cell are added without branches.

The originals stay in the files, so a build with `-DNO_FAST_TRAFFIC`, `-DNO_FAST_MAPSCAN`, `-DNO_FAST_POWERSCAN` or
`-DNO_FAST_SCAN` runs the old code. [`core_compare.sh`](../../tools/bench/core_compare.sh) compares both (see
[measuring.md](measuring.md)): every rewrite is bit-identical over 25 cities, 6 seeds and 10 game years. The power scan
was also run on 600 random maps, 280 of them with too little power, because the scan stops early then.

[PORTING.md](../../PORTING.md) lists each changed function of the original.

## Results

Emulated A3000, 68030 at 25 MHz, cycle-exact:

| | before | after |
|---|---|---|
| 24 simulation steps, Kobe | 8.1 s | 5.3 s |
| 24 simulation steps, Haight | 9.0 s | 6.2 s |
| power grid scan, Haight | 640 ms | 97 ms |
| pollution/land value scan, Haight | 140 ms | 73 ms |
| longest single step in the game | about 0.6 s | about 0.1 s |

The power scan went through three versions: first the same walk without function calls (640 to 180 ms), then the
bordered state map (130 ms), then setting the power bits during the walk, as the original does (97 ms). The walk is now
about 35 instructions per field; going further would mean visiting the fields in another order, which changes the
results.

## Compiler

The cross compiler is GCC in the Docker image `sacredbanana/amiga-compiler`.

- **GCC 6.5 miscompiled the core at `-O2`.** Traffic stayed away, too few residents were counted, the demand valves ran
  into their limits. Building one file at a time at `-O2` and comparing hashes found two causes. The m68k `peephole2`
  pass changed `s_traf.c` and `s_zone.c` (switched off with `-fno-peephole2`). And `s_eval.c` gave different results even
  at `-O1` when only the link order changed: a fault in the original code (below).
- **GCC 16** builds the core bit-identically at `-O1`, `-O2` and `-O3`, and identically to the native PC build.
- **`-O2` against `-O1`**: 2-4 % faster on the cycle-exact 68030. **`-O3`**: about 7 % faster, but the core grows from 79
  to 139 KB. We stayed with `-O2`: on a real 68020/030 with a 256 byte instruction cache, larger code can be slower, and
  the emulator does not show that reliably.
- `-m68030` and `-mtune=68030` produce the same code as `-m68020`. `-m68020-60` is about 2 % faster.
- `-m68060 -msoft-float` removes the 64-bit multiplications (which trap on a 68060 and are emulated in software there);
  `-m68020-60` does not.

## Faults of the original code

Comparing the core with the C++ engine [MicropolisCore](https://github.com/SimHacker/MicropolisCore) and running many
seeds found three faults that change the game (and a fourth that only broke the city name after saving); Jeff Quast
pointed us to a fifth, too much greenery lowering land value. They were
separate decisions, each described in the [CHANGELOG](../../CHANGELOG.md). In short below; symptom, original code, fix and
measured effect of each are in [core-faults.md](core-faults.md).

- **The citizens' vote read past its table** (`VoteProblems()` in `s_eval.c`, fixed in 0.8.18). `if (x > PROBNUM) x = 0`
  should be `>=`: every eleventh try read `ProblemTable[10]` and wrote `ProblemVotes[10]`, one past the end of both
  arrays. The result depended on what the linker put behind them. MicropolisCore has the same fault.
- **Traffic density wrapped round** (`s_traf.c`, fixed in 0.8.19). The density of a road is a byte, and 240 + 50 was
  stored as 34, so the busiest roads kept dropping back to almost no traffic. Clamping it to 240, as MicropolisCore does,
  makes busy roads count: in 14 cities with 64 seeds each, residents are about 7 % fewer after 5 years.
- **A loaded city was counted twice** (`DoSimInit()` in `s_sim.c`, fixed in 0.8.19). `SimFrame()` increments the phase
  counter before it runs a phase, so after loading the first step was phase 1, not 0. Phases 1-8 added their census to
  the full census of `DoSimInit()`, and the first evaluation saw twice the population, with police and fire stations
  counted double. One line fixes it: `Fcycle = 1023` (the next increment wraps to phase 0).

## What is left

Phase 11 (the power grid) of a big city still takes about 0.1 s on a 68030 at 25 MHz. All other steps are shorter. With
`DEBUG` the log names every step over 80 ms (`long step:`).

[Deutsche Fassung](../de/simulation.md)
