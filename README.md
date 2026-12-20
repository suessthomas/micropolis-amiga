# Micropolis for AmigaOS 3

![Micropolis 0.8.50 on an 800x600 screen: the budget window, the tool palette with the mini map below the speed buttons](docs/images/micropolis-0.8.50.png)


Micropolis (the open-source version of the original SimCity) for the Amiga with a native
Intuition front end and **RTG** graphics (Picasso96 / CyberGraphX) or the **AGA / ECS chipset** (no graphics card needed). The simulation is the original
C code; Tcl/Tk and X11 were replaced by an Amiga user interface.

![status](https://img.shields.io/badge/status-beta-brightgreen?style=plastic)

## What you need

| | |
|---|---|
| **OS** | AmigaOS 3.x (developed and tested on 3.2 only). Kickstart 3.2 recommended |
| **CPU** | 68020 or better (tested on real machines with a 68030/40 MHz and a 68060/50 MHz and in emulators; a 68030/50 MHz is the performance target) |
| **RAM** | 1 MB Chip + 2 MB Fast or more (the program itself takes about 1.5 MB, mostly fast RAM; checked with 1 MB chip RAM on an emulated ECS machine with a chipset screen) |
| **Graphics** | RTG card with Picasso96 or CyberGraphX (`cybergraphics.library` 40+) and a screen mode between 640x480 and 800x600 (4:3 / 5:4 shape; 8, 15, 16, 24 or 32 bit; 8 bit is used when available). **Or the Amiga chipset** (Kickstart 3.1, no card needed): AGA with 256 colours, OCS/ECS with 16 colours, in a hires interlaced mode of at least 640x400 (PAL 640x512, NTSC 640x400) |
| **System files** | `mathieeedoubbas.library`, `mathieeedoubtrans.library` (in `LIBS:` of any Workbench), `gadtools.library`, `asl.library` |
| **Sound** | via the system `sound.datatype` (datatypes.library, OS 3.0+): the original sound effects as 8SVX samples; they are loaded when first played. AHI is supported (tested with AHI 4.18). |
| **CPU libraries** | the right `680x0.library` for your CPU (68030/68040/68060), as AmigaOS 3.2 asks for |

On an emulator: FS-UAE with `graphics_card = uaegfx-z3` (Zorro III) and Picasso96 installed, or WinUAE with a virtual Picasso II+ graphics card and a current version of P96.

## [Micropolis Public Name License](https://github.com/suessthomas/micropolis-amiga/blob/main/MicropolisPublicNameLicense.md)
The name/term "MICROPOLIS" is a registered trademark owned by and exclusively licensed to Micropolis GmbH (Micropolis Corporation, the "licensor"). It is here (upstream) licensed to the authors/publishers of the "Micropolis" city simulation game and its source code (the project or "licensee(s)").

## Install

Unpack the archive anywhere, e.g. `lha x Micropolis-<version>.lha Work:`, then double-click the `Micropolis`
icon. Nothing else has to be installed (besides the RTG system and the standard Workbench libraries above).
The program finds its data (`res/`, `cities/`) next to itself, so it can be started from anywhere:

```
Work:Micropolis/Micropolis                 ; opens cities/haight.cty
Work:Micropolis/Micropolis my.cty          ; opens a city file (path relative to the current directory)
```

ToolTypes (icon information; remove the parentheses to switch one on): `CITY=cities/bruce.cty` city to open at start (directly, without the start menu),
`SIZE=800x600` screen size (640x480 up to 800x600; the tile view fills the screen, so more of the city is visible),
`DEBUG` write `micropolis.log`.
Command line: `Micropolis [city] [SIZE=WxH] [ASK] [DEBUG]`.

**RTG drawing:** the tile set can be kept in the graphics card's memory, so that the card copies the changed tiles itself and
only tiles with something on top (cars, the cursor, surf) go over the bus. That is faster where the bus is slow and the CPU fast
(68040/68060 with a Zorro II card), but slower on a 68020/68030, where every single blit costs a lot of CPU time. So for the
first seconds after the start Micropolis measures both ways, and a third that sends all changes of a picture as one
rectangle (good where a single call is expensive, as on the IndiECS), and keeps the fastest (`micropolis.log` with `DEBUG`
shows the result). ToolTypes to choose by hand: `BLIT=atlas` (tile set in the card's memory), `BLIT=wpa` (WritePixelArray for everything,
as up to 0.8.14), `BLIT=p96` p96WritePixelArray and `BLIT=chunky` WriteChunkyPixels (8 bit screens only), `BLIT=auto` (default);
`MERGE=n` lets a rectangle sent to the screen include up to n unchanged tiles to save a blit (default 0, `-1` = one blit per row
run as up to 0.8.14). As arguments: `blit=wpa`, `merge=-1`.

**Chipset drawing (AGA, ECS):** the screen is opened interleaved (no colour flicker while scrolling), and the picture
reaches the bitplanes in one of three ways: the tile set in chip RAM copied by the blitter, an own chunky-to-planar
conversion that writes straight into the visible parts of the window, or `WriteChunkyPixels`. Which one is fastest
depends on the CPU and the chip bus, so `BLIT=auto` measures them for the first minutes and keeps the fastest. By hand:
`BLIT=atlas`, `BLIT=wpa` (the own conversion), `BLIT=wcp` (`WriteChunkyPixels` only, as up to 0.8.20); `C2P=16` or
`C2P=32` the width of the own conversion; `DEPTH=4` / `DEPTH=8` for a chipset screen with 16 or 256 colours. How this was
measured: [docs/](docs/README.md).

**Screen mode:** by default Micropolis asks for the screen mode (RTG or chipset) at every start (a screen mode requester, then
"Always use this screen mode? - Always use it / Ask me next time"). With *Always use it* the mode is saved in
`ENVARC:Micropolis.prefs` and used without asking; *Ask for screen mode* in Project > Settings... switches the
question on again. `SIZE=` (ToolType or argument) skips the question and uses that size, `ASK` forces the question once. Startup problems (no suitable screen mode, missing data) are shown in a requester.

**AGA / ECS (no RTG card):** the list of the screen mode requester then shows the chipset modes (e.g. *PAL:High Res Laced*). On AGA the picture has all 256 colours; on OCS/ECS (16 colours) the game colours are reduced to a fixed palette of 16 (picked from the colours the tiles use most), which looks plainer but is fully playable. A 68020 or better is still needed; interlaced modes flicker on a normal monitor, a scan doubler / flicker fixer helps.

## Looks and feels like an Amiga program

- The game runs on its own **screen with a title bar**: drag the title bar down to see the Workbench behind it, use the depth gadget
  (top right) to send the screen back. The title bar shows version, date, funds, population and speed; the dark line below it shows the name of the city, the last message and the time of day.
- Messages, budget, city evaluation, history graphs, the query window and the overview map are **ordinary Amiga windows** on the game
  screen: drag them by their title bar, close them with the close gadget (the budget window's close gadget means *Continue*), bring
  them to the front with the depth gadget. They cannot be resized. Several can be open at once.
- The usual menus (right mouse button) work in every window.

<img width="1421" height="1132" alt="Micropolis 0.8.40" src="https://github.com/user-attachments/assets/a7634a27-3b2c-449a-b287-891295b58f7c" />

## Controls

| Action | How |
|---|---|
| Query | the Query tool opens a window at the top right with zone, density, land value, crime, pollution and growth, each in a dark field; crime, pollution and growth are coloured by their level (green good, yellow, red bad). Esc, Return or the close gadget closes it |
| Choose a tool | (hover an icon to see its name and cost at the top of the palette) click the button on the left (Query, Bulldozer, Roads, Rails, Wires, Parks, zones, power plants, ..., Chalk and Eraser for notes on the map) |
| Build | click or drag on the map; the white frame shows what will be built |
| Scroll | W A S D, mouse wheel, or move the mouse to the screen edge. Click or drag in the mini map or in the overview map |
| Menus | right mouse button: Project, Speed, Display, Windows, Map, Disasters |
| Speed | `0` pause, `1` turtle, `2` slow, `3` medium, `4` fast, also with the Amiga key (or the Speed menu, or the five small buttons in the tool palette; the current speed is highlighted). A game year takes 10 min / 120 s / 60 s / 20 s, the same on every Amiga that is fast enough (fixed clock from the timer.device); turtle is for exhibitions where the city runs all day. At *Pause* the game is silent: the ambient sounds fade out and no effects play |
| Budget | Windows > Budget: a GadTools window with the annual statement (taxes collected, funds paid, cash flow in red/green, current funds), tax rate and road/fire/police funding with - and +, what each fund needs and gets, and the Auto Budget switch; Continue (Return, close gadget) / Cancel (Esc) |
| Evaluation | Windows > Evaluation: public opinion (yes / no bars), the four worst problems with their poll share and a bar of how strong each is (red above the limit at which the game sends a warning, green below), statistics and the score with its annual change; the help explains the values and limits |
| Graphs | Windows > Graphs: residential, commercial, industrial, money, crime and pollution over the last 10 or 120 years, with the years below; check boxes (or a click on a name) show and hide each curve; the window gets a new value every game month while it is open |
| Mini map | below the speed buttons, the whole city with a white frame around the part on the screen; click or drag in it to scroll. The right mouse button over it switches the view: Problems (zones without power blink red, fires, floods, radiation, the monster and the tornado orange), Zones, Traffic, Pollution, Crime, Land value; the view is remembered. One pixel per tile from 512 lines, one per 2 x 2 tiles at 480 lines |
| Overview map | M or Windows > Map opens/closes the larger overview map, Map > Next overlay cycles power, traffic, pollution, crime, land value, ...; click or drag in it to scroll |
| Scenarios | Project > *Play scenario...* (also from the start menu) shows small pictures of the maps: Dullsville 1900, San Francisco 1906, Hamburg 1944, Bern 1965, Tokyo 1957, Detroit 1972, Boston 2010, Rio de Janeiro 2047 (each with its story and goal) |
| Tool keys | as in the original: `b` bulldozer, `r` road, `p` park, `t` wire, `x` rail, `z` zone query; typed cheat words (e.g. `fund`) work too |
| Start | at launch a requester asks: New city, Load city, Scenario or the current (default) city; not when a city is given (`CITY` tooltype or on the command line); Project > Settings... > Show start menu turns it off |
| Tool icons | uniform 32x32 icons by default; *Classic tool icons* in Project > Settings... > Display switches to the original pictures |
| Graphics sets | Display > Manage graphics sets > *Import from SimCity disk...* reads the disks "SimCity Graphics Set 1 & 2" of the original Amiga SimCity (Ancient Asia, Medieval Times, Wild West, Future USA, Future Europe, Moon Colony, plus the original graphics) and copies the sets to the drawer `gfx`; Display > Graphics set switches between them and Micropolis at once. The 8x8 pixel tiles are shown doubled, without surf and wind; the sets' own planes, helicopters, ships, monsters, tornadoes, explosions and trains replace the Micropolis ones (the trains of three sets in all 8 directions). *Tool icons of the set* (Project > Settings... > Display) also uses the sets' tool icons. Micropolis does not contain these graphics: you need your own disks. Your own sets (Display > Manage graphics sets): *Save tile template for AGA/RTG...* (64 colours as EHB) or *... for ECS...* (16 colours) writes the tiles of the set in use as an IFF picture to paint on (512 pixels wide, 16x16 tiles, buildings put together as on the map); *Read painted template...* turns a painted one into a graphics set; an ECS and an AGA/RTG version with the same name form one set, and each screen takes the version that suits it; *Delete graphics set...* picks a set from a list and removes it (both versions of a pair) from `gfx` after asking; the original Micropolis graphics set is built into the game and cannot be deleted |
| New city | Project > New City (and the start menu) opens a window: the city's name (the save requester suggests it as the file name), the difficulty and a preview of the terrain; the terrain settings trees, lakes, rivers and island (random or a fixed amount, remembered); *New terrain* makes a map with these settings, *Use this map* starts the city on the map shown |
| Level | Easy / Medium / Hard in Project > Settings... > Game and in the New City window (start funds of a new city; saved in the preferences) |
| Ambient sounds | quiet loops that follow the visible part of the map: sea where it shows mostly water, traffic hum over a city, birds and wind over open land (Project > Settings...; CC0 recordings, see `tools/ambient/SOURCES.md`) |
| Settings | Project > Settings... (Amiga+P): one window with Game (Auto Bulldoze, Auto Budget, Disasters, level), Messages (in the status line, as windows, jump to events), At program start (start menu, screen mode, language), Display (graphics set, tool icons of the set, classic tool icons, city and world animation) and Sound options: sound on/off, ambient sounds, "Speak tool names" (off by default), volume sliders for effects and ambient sounds, and the output: the system sound (sound.datatype, Paula) or **AHI** (`ahi.device`, unit 0 to 3: sound cards, mixing without channel conflicts; falls back to the system sound when the unit cannot be opened) |
| Animation | *City animation* (Project > Settings... > Display): the animated tiles (traffic on the roads, smoke, water, fire). The cars are part of the road tiles: with the animation off, the traffic only changes when the simulation finds more or less of it, so it seems to creep. Trains, planes, ships and the helicopter keep moving, as in the original, because they belong to the simulation. *World animation*: the surf along the coasts (waves that roll in, break and run back) and gusts of wind that pass over woods; separate so that a slow machine can switch it off |
| Undo / Redo | Project > Undo (Amiga+U) and Redo (Amiga+Z), or the two arrow buttons in the status bar, left of the time: the last 5 building actions (a road drawn with one drag is one step), with the money they cost; tiles the simulation changed in the meantime are left alone |
| Scrolling | W A S D, cursor keys, mouse wheel, or the mouse at an edge of the map: it scrolls after a short dwell and gets faster the longer the mouse stays (at the top edge the game status bar is the zone, not the first map row; nothing scrolls while the pointer is over a panel window or in the menu bar) |
| Help | `Help` key or Project > Help (AmigaGuide document `Micropolis.guide`) |
| Preferences | screen mode, options, level and window positions are remembered (ENVARC:Micropolis.prefs); the speed is saved with each city (a city saved paused starts at medium) |
| Language | Project > Settings... > Language: automatic (the system's locale), English, Deutsch or Polski (used from the next start; `lang=deutsch` on the command line, ToolType `LANGUAGE=`). Translations live in `l10n/*.ct` (FlexCat format, see `tools/l10n/l10n.py`); Polish is written without diacritics (the Amiga system fonts have no Latin-2 letters). **The German and Polish texts are machine translations and need review by native speakers.** |
| Quit | Esc or Project > Quit |
| Version | Project > About Micropolis (version, build, CPU, screen mode, free memory) |

The bars below the tool icons show what the city needs: **R**esidential, **C**ommercial, **I**ndustrial
(up from the white line = demand, down = too many). Events and warnings open a message window (Continue / Return / Space).

You can load and save cities (`.cty`, the original Micropolis format; `cities/` has the cities of the original Micropolis and `Jössnitz.cty`, a city by Thomas Süß made with this port). *Load City* also
imports cities of the original SimCity for the Amiga and the Atari ST (files without a name extension, e.g. `San Francisco`
from the SimCity disk): they are the same data in a MacBinary wrapper. An imported city is saved as a new `.cty` file; the original file is not
overwritten.

## Status

Works: simulation, building tools, map with animation and sprites, surf and wind, mini map with six views, overview map
with 14 overlays, budget, evaluation, history graphs, query and message windows, settings window, sound effects
(including the bulldozer's rumble), ambient sounds, AHI, scenarios, earthquake shake, undo / redo, city load / save,
new city with terrain settings, import of original Amiga SimCity cities and graphics sets, own graphics sets, menus,
disasters, event messages, English / German / Polish.
Bugs and wishes: see the [issues](../../issues).

## Troubleshooting

- *A requester says no screen mode:* Picasso96 or CyberGraphX is not running and the Amiga chipset offers no mode of at least 640x400 (needs Kickstart 3.1, graphics.library 40), or the card offers no mode of at least 640x480.
- *"Cannot find the program data":* keep the `Micropolis` program together with its `res` and `cities` drawers.
- *Slow picture:* with Picasso96 set **AsyncBlits** (`ENVARC:Picasso96/AsyncBlits` = `Yes`, or in P96Prefs): 15-20 % faster on a ZZ9000. Prefer an **8 bit** screen mode; on an Indivision ECS V4 a 16 bit mode takes almost twice as long. On a slow machine, switching *City animation* off (Project > Settings... > Display) saves the most work. The game chooses its drawing method by itself (`BLIT=auto`); the `DEBUG` log shows the choice in the line `blit auto:`.
- `micropolis.log` is only written with the DEBUG option; attach it to bug reports.

## Building from source

Needs Docker (uses the `sacredbanana/amiga-compiler` image: Bebbo's amiga-gcc). Since 0.8.18 the releases are built with
GCC 16 (the image as of November 2026, before that GCC 6.5); older images still build correct code.

```
tools/fetch_upstream.sh      # clones the original sources (needed for graphics and message texts)
./build.sh                   # -> out/ and ../AmigaProjekt/workbench/share/Micropolis (adjust the path in build.sh)
tools/release.sh             # -> out/release/Micropolis-<version>.lha
```

`src/core` is the original simulation (copied from upstream `src/sim`, Tcl/Tk/X11 removed, changes marked
`AMIGA`), `src/amiga` is the new front end. What is from upstream, what was replaced and what is left out on purpose is
listed in [PORTING.md](PORTING.md). `tools/bench/fsuae_run.sh` (and `winuae_run.sh`)
boots a copy of an installed AmigaOS 3.2 disk image in FS-UAE (WinUAE) on Linux with the last build as drive `MTest:` and
runs test commands in it (A3000 with Picasso IV, A4000 AGA, A1200, 68060).

How the port was made fast on 68020 to 68060, on graphics cards and on AGA/ECS (measurements, techniques, tools to check
them) is described in [docs/](docs/README.md) (English and German).

## License

Micropolis is free software under the **GNU GPL v3** (see `COPYING`), with the additional terms of the
original release: the name "SimCity" is a trademark of Electronic Arts and is not used or licensed here.
The graphics, sounds and texts come from the original Micropolis distribution
([osgcc/simcity](https://github.com/osgcc/simcity)) and are © Electronic Arts.
Original game design by Will Wright, Unix/X11 version and open-sourcing by Don Hopkins.
Amiga port by this repository's authors. No Kickstart or Workbench files are included.

## Tests

`tools/test/run_tests.sh [--quick]` (Docker must be running):

- **Notifications:** every `UI...` notification the simulation core sends must have a handler in `src/amiga/main.c` or a reason in `tools/test/ui_ignored.txt` (this would have caught the lost budget handler).
- **Screens:** the game is started in the emulator with debug arguments (`show=budget`, `lang=deutsch`, `speed=0`, `hover=N`, `load=SECONDS,FILE`, ...; `det` makes the picture deterministic) and writes its exact frame buffer (`dump=`); the test finds texts in it by rendering them with the game's own font. 10 cases, about 40 s each.
- **Bit-identical core:** `tools/bench/core_compare.sh [REV]` builds the core natively from a git revision and from the working tree and compares every city with several seeds step by step (see [docs/en/measuring.md](docs/en/measuring.md)).
- **Core parity:** the simulation core is run for 12 months in the Amiga build and in a native build of the same code and the results are compared with tolerances (the original Micropolis code is only reliable with `-O1`, see the Makefile).
