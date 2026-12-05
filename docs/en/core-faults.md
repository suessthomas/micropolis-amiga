# Faults found in the original simulation code

While making the simulation faster (see [simulation.md](simulation.md)) we compared it closely: the Amiga build against
a native PC build, the old code against the new, and our core against
[MicropolisCore](https://github.com/SimHacker/MicropolisCore), the C++ engine that Don Hopkins derived from the same
code. That turned up four faults in the original C code of Micropolis (`upstream/src/sim`); Jeff Quast pointed us to a
fifth. They are present in every version built from it.

Four of them change how the simulation runs on. Fixing them was a separate decision each time, made after measuring
the effect over many cities and seeds, and each is written in the [CHANGELOG](../../CHANGELOG.md). Every change in
`src/core` is marked with an `Amiga port:` comment and listed in [PORTING.md](../../PORTING.md).

| Fault | File | Fixed in | Effect on the game | MicropolisCore |
|---|---|---|---|---|
| [The citizens' vote reads past its table](#1-the-citizens-vote-reads-past-its-table) | `s_eval.c` | 0.8.18 | problem votes about 7 % higher, simulation almost always unchanged | has the same fault (open pull request #18 fixes it) |
| [Traffic density wraps round](#2-traffic-density-wraps-round) | `s_traf.c` | 0.8.19 | busy roads count; cities with much traffic grow less | correct |
| [A loaded city is counted twice](#3-a-loaded-city-is-counted-twice) | `s_sim.c` | 0.8.19 | correct first evaluation; no artificial growth after loading | correct |
| [The city name after saving](#4-the-city-name-after-saving) | `s_fileio.c` | 0.8.20 | none on the simulation; the status line showed garbage | not applicable (other file handling) |
| [Too much greenery lowers land value](#5-too-much-greenery-lowers-land-value) | `s_scan.c` | 0.8.30 | parks, trees and water raise land value and lower crime as intended | has the same fault |

## How the faults were found

- **Hash runs.** With a fixed clock and seed, the simulation prints hashes of all its tables after every step
  ([measuring.md](measuring.md)). Two builds of the same code must give the same hashes. When they did not, the first
  step and table that differ pointed to the cause.
- **Link order.** One file gave different results when only the order of the object files changed. Correct C code
  cannot depend on that; reading out of bounds can.
- **Comparing with MicropolisCore.** Where its C++ code differs from the C code in a detail (a clamp, the order of a
  counter), one of the two is usually wrong.
- **Many seeds.** A single run of a city is chaotic: one random number more changes everything after it. Effects were
  judged over 14 to 24 cities with up to 64 seeds and 10 game years each, not from single runs.

## 1. The citizens' vote reads past its table

**Symptom.** None visible at first. But `s_eval.c` gave different results when only the link order of the program
changed, even at `-O1`. This looked like a compiler fault for a long time.

**Cause.** `VoteProblems()` lets 100 citizens vote on the city's problems (crime, pollution, housing, taxes, traffic,
unemployment, fire). It goes round the table of problems up to 600 times:

```c
short ProblemTable[PROBNUM];              /* PROBNUM is 10; entries 0..6 are used, 7..9 are 0 */
short ProblemVotes[PROBNUM];
...
while ((z < 100) && (count < 600)) {
  if (Rand(300) < ProblemTable[x]) {
    ProblemVotes[x]++;
    z++;
  }
  x++;
  if (x > PROBNUM) x = 0;                 /* original: x reaches 10 */
  count++;
}
```

With `>` the index reaches `PROBNUM` (10): every eleventh try reads `ProblemTable[10]` and writes `ProblemVotes[10]`, one
past the end of both arrays. Whatever the linker placed behind the table decides whether that try is a vote, and a write
to `ProblemVotes[10]` changes that neighbouring variable.

**Fix.** `if (x >= PROBNUM) x = 0;`

**Effect.** Measured over 4 cities, 3 seeds and 5 game years: 11 of 12 runs stayed bit-identical, because the vote loop
almost always runs all 600 tries either way and calls `Rand()` equally often. One run differed after about 3 years, by
under 1 % of population. The problem percentages in the evaluation are about 7 % higher, since no try is wasted on the
eleventh slot; their order stays the same.

**Elsewhere.** MicropolisCore has the same fault in `voteProblems()`. A pull request there
([SimHacker/MicropolisCore#18](https://github.com/SimHacker/MicropolisCore/pull/18)) makes the same change.

## 2. Traffic density wraps round

**Symptom.** On the busiest roads the heavy traffic animation flickered on and off, and the traffic map showed gaps.

**Cause.** When a car from a zone reaches its destination, `SetTrafMem()` in `s_traf.c` adds 50 to the traffic density
of every road field on the way. The density is stored in a byte (`TrfDensity`, 0 to 255):

```c
z = TrfDensity[SMapX >>1][SMapY >>1];
z += 50;
if ((z > 240) && (!Rand(5))) {           /* only in one of five cases ... */
  z = 240;
  ...                                     /* ... send the police helicopter there */
}
TrfDensity[SMapX >>1][SMapY >>1] = z;     /* 290 is stored as 34 */
```

The value is clamped to 240 only together with the helicopter, in one case of five. In the other four, 240 + 50 = 290
is stored in the byte as 34. So the busiest roads kept falling back to almost no traffic.

**Fix.** One line after the helicopter block: `if (z > 240) z = 240;`. The `Rand(5)` call stays where it is, so the
sequence of random numbers does not change.

**Effect.** This makes the game harder, because busy roads now count. Heavy traffic fields are 2 to 4 times as common,
pollution is up to 4 points higher, and cities with much traffic grow less. Over 14 cities with 64 seeds each, residents
are about 7 % fewer after 5 years and 6 % after 10 years (Wetcity -19 %, Haight -13 %), funds a few percent lower. Better
road networks and rail help. Saved cities stay valid.

**Elsewhere.** MicropolisCore clamps the value in every case.

## 3. A loaded city is counted twice

**Symptom.** Right after loading a city the title bar showed the right population; a few seconds later, at the first
evaluation, twice as much (Haight 214,260, then 428,260); a game year later the right value again. The city score
dropped sharply at that second evaluation (Kobe 700 to 480), and cities grew unusually fast in the first months after
loading.

**Cause.** The simulation runs in 16 phases. Phases 1 to 8 each scan an eighth of the map and add what they find to the
census; phase 0 clears the census and evaluates the city. `SimFrame()` increments the phase counter *before* it runs a
phase:

```c
  if (++Fcycle > 1023) Fcycle = 0;        /* end of SimFrame() in the original */
/*  if (InitSimLoad) Fcycle = 0; */
  Simulate(Fcycle & 15);
```

After loading, `DoSimInit()` scans the whole map once (the census is now complete) and sets `Fcycle = 0`. So the first
phase after loading is 1, not 0. The commented-out line shows that the original authors looked at this spot; it is
not active in any version. Phases 1 to 8 add a second census on top, and the first evaluation sees everything
twice: the population, but also police and fire stations. Worse, the scan counter is still 0 at that point, so the crime,
fire, pollution and population density scans all run in the same cycle with these doubled maps. Crime is far too low for
about 18 steps (Wetcity 56 instead of 90), which lets the city grow artificially.

**Fix.** `Fcycle = 1023;` in `DoSimInit()`: the next increment wraps to 0, and phase 0 comes first.

**Effect.** The first evaluation after loading is right. Over 14 cities with 64 seeds each: the score after the first
year is about 150 points higher, residents are about 5 % fewer in the first two years (the artificial growth is gone),
and after 10 years the cities are the same as before (no significant difference). Funds are unchanged.

**Elsewhere.** MicropolisCore does not have this fault: its `simulate()` runs the current phase first and increments
the counter at the end.

## 4. The city name after saving

**Symptom.** After *Save City* the status line showed `? ???` or other garbage instead of the city name (GitHub issue
#6). Saving into a drive's root (`DH0:name.cty`) gave the city the name `DH0:name`.

**Cause.** `SaveCityAs()` in `s_fileio.c` cuts the extension and the path from the file name, makes its own copy of the
rest, and then passes the wrong pointer to `setCityName()`: `cp`, which points into the caller's buffer, instead of the
copy. The caller's buffer is gone right after saving. Loading always used a copy. And the path was cut only after a `/`,
which is not enough for AmigaDOS names like `DH0:name`.

**Fix.** `setCityName(filename)` with the copy, and the path is also cut after a `:`.

**Effect.** None on the simulation.

## 5. Too much greenery lowers land value

**Symptom.** Adding parks or trees to a city could lower its land value and raise its crime. Jeff Quast found this by
experiment and describes it as "park overflow" in his article
[A Perfect SimCity](https://www.jeffquast.com/post/a-perfect-simcity/): more than about half of a block green is
already harmful. He pointed us to it in a comment on MicropolisCore pull request #18.

**Cause.** `PTLScan()` counts 15 points for every tree, park or water tile in a 4x4 block (`Qtem`, at most
16 x 15 = 240). `SmoothTerrain()` in `s_scan.c` then averages each block with its four neighbours into `TerrainMem`,
which `PTLScan()` adds to the land value:

```c
TerrainMem[x][y] = (unsigned char)((z >>2) + Qtem[x][y]) >>1;   /* original */
```

The cast to a byte comes before the halving. The sum of the neighbours' average and the block's own value can reach
480; from 256 on it wraps. A district with 9 green tiles in every block gives 135 + 135 = 270, stored as 14 and halved
to 7 instead of 135.

**Fix.** The parenthesis around the halving: `(unsigned char)(((z >>2) + Qtem[x][y]) >>1)`. The Amiga build is
bit-identical to the native build with it (4 cities, 96 steps).

**Effect.** Measured over 25 cities with 64 seeds each and 10 game years. 23 cities are affected; the two others have
no greenery. The average of the terrain map often doubles (Southpac 92 to 209), so the overflow happened all the time.
After 10 years: land value 2 to 10 % higher in most cities, much more in green ones (Southpac +51 %, Happisle +39 %,
Wetcity +27 %, Haight +26 %); crime 1 to 4 % lower, in green cities up to 29 % (Southpac). Population changes little
and in both directions (-8 % to +8 %, mostly within the noise). The score changes little in most cities but drops in
very green ones (Happisle -24 %, Med_isle -12 %), because the evaluation counts a high land value as the "housing"
problem (land value x 0.7). That is original behaviour.

**Elsewhere.** MicropolisCore has the same line in `smoothTerrain()` (`scan.cpp`). Jeff Quast did not submit a fix
there, because MicropolisCore keeps the original behaviour.

He also mentioned the unemployment term, which goes negative when there are more jobs than residents and then raises
the score. We measured it as well (it is negative in 20 of 25 cities, the population is unchanged, the score drops by
5 to 12 % when it is clamped) and kept it: it looks like an intended reward rather than a fault, and clamping it would
make the scenarios Tokyo, Boston and Rio, which need a score above 500, harder.

## Not faults of the code

Two other problems looked like faults of the simulation, but were not:

- **GCC 6.5 at `-O2`** built `s_traf.c` and `s_zone.c` wrongly (the m68k `peephole2` pass): traffic stayed away, too few
  residents were counted. It is a compiler fault; GCC 16 builds the same code correctly (see
  [simulation.md](simulation.md)).
- **The speed depended on the display** up to 0.8.19. That was the Amiga front end, not the core (see
  [timing.md](timing.md)).

[Deutsche Fassung](../de/core-faults.md)
