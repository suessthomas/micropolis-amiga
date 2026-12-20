# Changelog

Older versions: see the release notes on GitHub (v0.1 to v0.8.1).

## 0.8.50 (20 December 2026)

### Added
- A mini map below the speed buttons: the whole city in zone colours (residential light green, commercial blue,
  industrial yellow, roads/rails/power lines grey, woods dark green, water dark blue, fire red, other buildings light
  grey) with a white frame around the part on the screen. A click or drag in it scrolls there. One pixel per tile where
  there is room (from 512 lines), one per 2 x 2 tiles at 480 lines, none when even that does not fit. Drawn once a game
  month, after a stroke of a tool and when the view stops moving (not during scrolling; while dragging in the mini map the frame follows the mouse at once, from a copy of the map), from a colour table: one look-up
  per tile.
- Classic tool icons: the airport icon is 42 x 42 like stadium, seaport and power plants (frame and corners of the
  original, inside the runway crossing and the terminal) and sits between the coal and the nuclear power plant, so the
  mini map has room below the speed buttons. At 480 lines the R C I bars then take their flat form.

### Changed
- Mini map: new default view "Problems": a calm map (land dark grey, buildings light grey, roads mid grey) on which
  zones without power blink red and fires, floods, radiation, the monster and the tornado blink orange. The right mouse
  button over the mini map switches the view (Problems, Zones, Traffic, Pollution, Crime, Land value; elsewhere it still
  shows the menus); the name shows in the status line and the view is kept in the settings (MINIVIEW).
- Query window: drawn with the screen font like the evaluation, each value in a dark sunken field, the width fits the
  longest word of the language. Crime, pollution and growth are coloured by their level: the two better of the four
  levels green, the third yellow, the worst red; growth: declining red, stable plain, growing green.
- Message window (alerts, disasters, scenario stories, win/lose, About): drawn with the screen font like the evaluation,
  the text in a dark sunken field, a real GadTools "Continue" button; the window is as high as its text. Titles are in
  normal case instead of capitals ("Crime alert!", de "Kriminalitätsalarm!").
- German: "Pollution" is now "Umweltbelastung" everywhere (map view and menu Map, graphs, query, evaluation) instead of
  "Verschmutzung" / "Umweltverschmutzung", also in the pollution alert ("Die Umweltbelastung in Ihrer Stadt ...");
  the status line messages keep their wording. The legend of the graph window sizes its columns to the names, so the
  longer word fits.
- Evaluation: next to the poll share of each of the four worst problems a bar shows its strength, the value the game
  itself computes (0-255). It is red above the limit at which the game complains with a message (crime 100, pollution
  60, traffic 60, tax rate 12 %), green below; housing costs, unemployment and fires have no such limit and get a blue
  bar. The help (en/de/pl) has a new page "City evaluation" with the poll, the values, the limits, the score and the
  assessed value.
- The history graphs are a GadTools window like the evaluation: the curves in a dark sunken field with the years
  below (every 2 or 20 years), the range as two radio buttons (10 / 120 years, the range also in the title), the six
  series as check boxes with their colour (a click on the name works too) and a GadTools Close button. The window is
  as wide as its texts need (at least 360 px of curves) and draws the new value every game month while it is open.
- The city evaluation is a GadTools window (screen font, GadTools Close button) in the style of the budget and settings
  windows: two columns with frames, the poll (yes / no as green and red bars), the worst problems with poll share
  and strength bar (see below), statistics in dark fields and the overall score with its annual change (red / green) and a bar on the
  scale 0-1000. It still does not stop the game: the main loop passes its messages through GT_FilterIMsg.
- The budget is a GadTools window (system font, movable): the annual statement of the past year (taxes collected, the
  new line "funds paid", cash flow red/green, current funds) and below it the tax rate and the three funds with the -
  and + buttons, new columns "needed" and "paid" for each fund, and the Auto Budget switch. Continue (Return, close
  gadget) keeps the settings, Cancel (Esc) puts the old ones back. The ambient sounds keep playing while it is open.
  "Previous funds" is gone (current funds minus cash flow).
- Project > "Settings..." (Amiga+P, below "Save City As...") opens one GadTools window with all settings in five groups:
  Game (auto bulldoze, auto budget, disasters, level), Messages, At program start (start menu, screen mode, language),
  Display (graphics set, tool icons of the set, classic tool icons, city and world animation) and Sound options (the
  former sound window: switches, output, volume sliders). The sound switches, volume sliders and the output (system or
  AHI) act at once while the window is open (the ambient sounds keep playing; an AHI unit that cannot be opened shows
  "system" again). OK (Return) applies and saves, Cancel (Esc) changes nothing. The Options menu is gone; the Display
  menu keeps the choice of the graphics set and "Manage graphics sets".
- The info windows are grey like the Workbench too: City Evaluation, History graphs, messages and About, Budget, Sound
  options, Query and the overview map. Buttons are raised grey with black text, the text and the graph sit in dark sunken fields with white text, as the name field and the message line of the
  status bar. Check boxes and slider grooves are sunken, the slider knobs raised.
- Budget: the cash flow is shown red when it is negative and green when it is positive. In German it is now called
  "Jahressaldo" instead of "Cashflow".
- German: the evaluation says "Anlagenwert" instead of "Schätzwert" (the value of roads, rails, stations, plants, ports
  and the airport, as the core adds it up).

### Fixed
- On 8 bit screens (RTG and AGA) the mouse pointer and the busy clock were blue: their colours are the palette entries
  17-19, and the game palette has blue there. They now get the pointer colours of the user's preferences. The classic
  tool icons, the only graphics that used these entries, take their colours from three new entries.

## 0.8.40 (13 December 2026)

### Added
- `BLIT=auto` on RTG screens measures a third way: WritePixelArray with all changed cells of a picture sent as one
  rectangle (the unchanged cells between them go along, as with `MERGE=40`). It is taken only when it needs at most half
  the time per changed cell of the best other way, because the frame buffer must then follow every scroll step (+20 ms
  a step at 640x480 on an emulated 68030/25). For cards where a call costs much and a pixel little: the IndiECS on an
  A500 (68030/40, 768x576, 8 bit) needs about 700 us per call but 65-73 ns per pixel; there one rectangle took 157 us
  per changed cell against 500-765 us, and sending a picture 27-40 ms instead of 66-108 ms. A `MERGE=` tooltype
  leaves the measuring of this way out.
- Display > Manage graphics sets > "Delete graphics set...": a list of the imported and own sets (the original
  Micropolis graphics set is built into the game, not in the list and cannot be deleted); the chosen one (both versions of an ECS/AGA pair) is removed from the drawer
  gfx after asking. If it was in use, Micropolis is used again; otherwise the set in use stays. Test option
  delset=FILE.
- Test option `blittest` (ToolType BLITTEST, turns the log on): after the third picture, a 128 x 128 block is copied
  20 times inside the screen, filled, sent from fast RAM and put together from 64 atlas tiles; the times and where
  P96 keeps the screen and the atlas go into the log. Shows whether a graphics card copies by itself (its own blitter).
  It also sends the block as 64 single tiles and works out the fixed cost of one call and the cost of a pixel.
- The log tells once more where P96 keeps the tile atlas after BLIT=auto has used it for its measurement.
- Graphics sets of the original Amiga SimCity: Display > Manage graphics sets > "Import from SimCity disk..." reads the disks
  "SimCity Graphics Set 1 & 2" (Ancient Asia, Medieval Times, Wild West, Future USA, Future Europe, Moon Colony, and
  the original graphics of the game on both disks). Choose any file on a disk (the requester opens on an inserted
  "Ancient Cities" or "Future Cities" disk with file1.dat filled in; afterwards it reminds of the other disk); all its
  sets are unpacked (the files are XOR-coded and LZSS-packed) and stored as PROGDIR:gfx/<name>.mts (about 125 KB
  each). The same submenu switches between them and Micropolis while the game runs (tiles, colours, overview map,
  atlas; 16 colour screens choose their colours again); the choice is remembered (TILESET=). The sets have 8x8 pixel
  tiles in 64 colours (Extra Half-Brite) in the order of the Micropolis tile numbers; they are shown doubled, in
  palette entries 128-191, without surf and wind. The sets bring their own moving objects too, imported with them and
  drawn doubled in place of the Micropolis ones: plane, helicopter, ship, monster, tornado, explosion and train (Moon
  Colony: space shuttle, small spacecraft, worm, hover boat, meteor shower, capsule; Medieval Times: dragon, witch,
  galleon, ogre, horse cart ...). Trains of Ancient Asia, Medieval Times and Wild West have pictures for all 8
  directions; the drawing chooses them from the direction of travel the core already keeps (no change to the
  simulation). The bus stays the Micropolis one, and so does the monster of the original graphics, which have none.
  Sets imported by a test version without objects keep working with the Micropolis objects; import them again to get
  theirs. Their 14 tool icons (22x20) are imported too, enlarged to 33x30 (every new pixel the average of the old ones
  it covers, then the nearest colour of the set); Display > Graphics set > "Tool icons of the set" shows them in the
  grid of the uniform icons (preferences SETICONS=, off by default). The chosen tool is drawn pressed in (shifted,
  darker edge). The old game had one power plant icon (it asked for coal or nuclear); the nuclear plant gets an icon
  made at import: the frame of the set's power plant icon around the set's nuclear plant from its 4x4 tiles. Query,
  chalk and eraser have no icon in the sets: they get the Micropolis symbol in the set's style, made when the set is
  loaded (the frame of its power plant icon, inside per row the most common colour of all its icons - sky, horizon,
  ground - and the symbol in the set's colours with a shadow; res/setglyphs.bin). Micropolis ships none of these graphics. New
  test options: importset=PATH, tileset=NAME, shot.
- Graphics sets of your own with 16 x 16 tiles, painted in Deluxe Paint, Personal Paint or the like. Display > Manage
  graphics sets > "Save tile template for AGA/RTG..." and "... for ECS..." write the 960 tiles of the set in use as an IFF ILBM
  picture (ByteRun1) to paint on: 512 x 816 pixels, tiles of 16 x 16 on a 16 pixel grid; buildings of several tiles
  stand together as on the map (one free tile apart), terrain, roads, rails, small houses and animation pieces run in
  rows of 32 (tileset_tpl_layout in tileset.c, also for reading it back).
  - AGA/RTG: 6 planes, 64 colours as Extra Half-Brite (32 free + 32 at half brightness), so it can be painted on any
    Amiga; the Micropolis tiles (15 colours) get 16 shades to paint with as colours 16..31. A painted set with 64 free
    colours keeps them (no EHB).
  - ECS: 4 planes, 16 colours: the 4 a 16 colour screen keeps for the user interface (black, grey, white, bar blue)
    and 12 free (a set with more colours is reduced to them). ECS/OCS cannot show EHB in the HiRes the game needs, so
    this is what such a screen shows.
  "Read painted template..." makes a graphics set of a painted template (IFF ILBM, 512 pixels wide and the template's
  height, up to 64 colours - 7 or 8 planes are taken when no tile uses a colour above 63 -, packed or not, a mask plane
  is skipped, EHB pictures with 32 colours get the other 32 at half brightness). The set is named after the file ("My
  Town_tiles.iff" -> "My Town", "_ecs" is dropped too), saved as gfx/<name>.mts (format MTS3: tiles 16 x 16, no objects
  yet) or, from a template with 16 colours or fewer, gfx/<name>_ECS.mts (MTSE); asked before an existing set is
  replaced, chosen at once. Two files with the same name are one set in the menu (a modder can deliver a pair): a 16
  colour screen loads the ECS version, all other screens the other one; a single version is used everywhere. A 16 colour
  screen takes the 16 colours of an ECS version as they are instead of choosing its own. Checked in FS-UAE: round trip
  of the Micropolis tiles and of a graphics set pixel for pixel, the ECS template shows Micropolis in the same colours,
  the pair loads the ECS version on ECS and the other on RTG, the ECS screen has exactly the set's 16 colours. New file
  src/amiga/iff_ilbm.c; test options template=PATH, template16=PATH, templatein=PATH.
- New City (Project menu and start menu) opens a window instead of making a random map at once: the name of the city
  (shown in the status line; the save requester suggests it as the file name), the difficulty, and a preview of the
  terrain with its settings (trees, lakes, rivers, island: Random as before or a fixed amount; remembered in the
  preferences as TERRAIN=). "New terrain" makes a map with the settings, "Use this map" starts the city on exactly the
  map shown, Cancel keeps the current city (from the start menu: back to the start menu). A GadTools window, as planned for
  the dialogs. Saving a new or scenario city without a file name now suggests the city's name.
- The bulldozer rumbles again as in the original: when the mouse button goes down and for each field it clears (at
  most once per 0.35 s, a little longer than the sound, so one rumble never cuts off or overlaps the last one; that
  crackled). Silent with sound switched off and at "Pause".

### Fixed
- **A saved city starts with its own speed:** the city file has always held the speed (as in the original), and
  "Load City" used it, but at program start the city was set to medium. Now the start uses it too; a city saved paused
  starts at medium. The turtle is kept as well: a mark in a free place of the file, behind the original's values
  (other versions ignore it; the simulation is unchanged). The unused SPEED= line of the preferences is gone.

### Changed
- The menus are tidied up. Options holds Game (Auto Bulldoze, Auto Budget, Disasters, the level), Messages (in the
  status line, as windows, jump to events), Sound options, Language and At program start (show the start menu, ask
  for the screen mode). The new menu Display (where Scenarios was) holds Graphics set (the sets and the set's tool
  icons), Manage graphics sets (import from the SimCity disks, the tile templates, delete), City animation, World animation
  and Classic tool icons. German: "Gezeichnete Vorlage einlesen...". The menu bar is 546 pixels wide in German
  (640 available).
- The menu "Scenarios" is gone: Project > "Play scenario..." (between "About Micropolis..." and "New City") and
  "Scenario..." in the start menu open a GadTools window with all eight scenarios, four in a row: the year, a small
  picture of the map (read from its res/snro file, the running city is not touched; twice as large when the screen has
  room) and a button with the city's name; a click on the button or the picture, or the keys 1..8, start it, Cancel or
  Esc go back. Without GadTools the old requesters remain. New test option scentest.
- The R C I demand bars look raised: lighter on the left and top, darker on the right (and at the bottom of a bar
  below the line). Six new palette entries (200-205); on 16 colour screens they take the nearest of the 16 colours
  and do not change them.
- **The tool palette has the grey 3D look of the Workbench**, like the menus, the window frames and the new GadTools
  windows: a grey panel, every tool icon in a raised frame, the chosen tool and the chosen speed pressed in (instead of
  the orange button). Name and cost and the demand display sit in dark fields set into the panel. The demand field is
  as wide as the frames of the icons, with more room above the bars, and R C I are written in the colours of their
  bars. No new colours: on 16 colour screens the panel uses the four fixed system colours (black,
  grey, white, dark blue). The classic tool icons and the icons of a graphics set stand on the grey panel, too.
- **The status bar is grey, too**, with dark fields set into it for the name of the city (as wide as the field of name
  and cost below it), the last message and, at the right end, the time of day. **Undo and redo moved into it**, as two
  arrow buttons left of the time, the arrows now in the middle of their buttons (the undo arrow touched the right edge).
  The bar is 21 instead of 16 pixels high, which is what was left below the map at 640x480: the map shows as many rows
  as before (28 at 640x480, 30 on a 640x512 chipset screen, 35 at 800x600). At 640 pixels a message has room for 47
  characters (54 before). The five speed buttons below the demand display are 22 pixels wide now and line up with it.
  A dark line under the bar and the one left of the map set the map off like the dark fields; right and at the bottom
  the edge of the screen ends it (a light edge over the map's last pixel column made scrolling 14 to 38 % slower on an
  emulated 68030, so there is none). The message field starts right above that left line, and the name field of the
  tool palette starts on the dark line, so the edges run on without a step.
- "About Micropolis" names the authors of the Amiga version, Jörg Müller and Thomas Süß, next to Will Wright (original
  design) and Don Hopkins (Unix version). The blank line under the build line is gone so the box still holds everything.
- Chipset screens start faster: the tile atlas in chip RAM is written with our own chunky-to-planar conversion instead
  of WriteChunkyPixels. In WinUAE (A3000, PAL HiRes Interlace, 16 colours) the screen stayed black for 5.4 s while the
  atlas was made; emulated 68030/25: ECS 1.6 -> 0.84 s, AGA 1.2 -> 0.4 s. The atlas is made 16 rows at a time in a 2 KB
  buffer in fast RAM and copied into chip RAM in longs (half the chip RAM accesses, which wait long on a 16 colour HiRes
  screen): ECS 1.0 -> 0.65 s, AGA unchanged. The DEBUG log gives every line up to the first picture the time since the
  start (ms), also the steps of the atlas.
- Importing a graphics set disk is about three times faster (emulated 68030/25: 36 -> 12.5 s per disk) with the same
  result: the colours of the tool icons are found with a table of squares, a shortcut for one-colour areas and a small
  cache (6.4 -> 1.3 s per set); bitplanes become pixels 8 at a time; SIM.DAT and BASE.DAT are no longer unpacked, and the
  second part of the original only once. The DEBUG log gives the time of every import step.
- The build revision gets a "+" only for uncommitted changes to the program's files, not for stray untracked files (the
  "a5b48dd+" in 0.8.30 came from a leftover log file; the code was that commit).

## 0.8.30 (5 December 2026)

Why a new release: Micropolis now draws much faster without a graphics card (AGA and ECS) and no longer flickers there
while scrolling; slow machines draw fewer cells per picture and scroll at the same speed as fast ones; a fifth fault of
the original simulation is fixed (too much greenery lowered the land value); 1 MB of chip RAM is enough. The version jumps
from 0.8.20 to 0.8.30 because of the size of the round. New: a documentation of how the port was made fast, in English and
German (`docs/`), and measuring tools (`tools/bench/`, `Tools/C2PBench` in the archive).

### Changed
- **The two longest simulation steps are shorter again on a 68030:** pollution/land value (`PTLScan`) looks up every map
  field in a table instead of a chain of comparisons and adds the four fields of a half-size field without branches; the
  power grid scan keeps a border of non-conducting fields around its state map (no edge tests per neighbour) and sets the
  power bits on the visit, as the original. Emulated A3000 (68030, 25 MHz), Haight: power grid 124 -> 97 ms, pollution/
  land value 97 -> 73 ms; in the game only the power grid of a big city still takes about 0.1 s. Bit-identical to 0.8.20
  (25 cities incl. Jössnitz, 6 seeds, 10 game years each; the power scan also on 600 random maps, 280 with too little
  power).

- **Chipset screens (AGA, ECS) draw faster:** besides `WriteChunkyPixels` there is now an own chunky-to-planar
  conversion (16 pixels at a time with the classic merge network, each plane word written once, nothing read back from
  chip RAM; written straight into the visible parts of the window: the layer's clip rectangles are honoured, menus and
  windows on top stay intact), and the tile atlas (`BLIT=auto`/`atlas`) now also works on chipset screens: the blitter
  copies tiles from a planar copy of the tile set in chip RAM. Real hardware, ECS with 16 colours, per 16x16 cell:
  **A500 with a 68030 at 40 MHz 953 -> 409 us** (large areas 619 -> 360 us), **A2000 with a 68060 at 50 MHz 310 -> 182 us**
  (large areas the same, there the chip bus is the limit). `WriteChunkyPixels` suffers much more from a slow 16 bit chip
  bus than the new code. Which way is fastest still depends on the machine, so `BLIT=auto` measures them for the first
  minutes (the atlas, the new code, on a 68040/060 also its 32 pixel variant, and `WriteChunkyPixels`) and keeps the
  fastest; the log shows the result (`blit auto: ...`). Pictures during which an open menu or requester held up the
  drawing are left out of the measurement. Checked pixel for pixel against the frame buffer (the test option
  `scrollcheck` now also reads chipset screens). New tooltypes: `BLIT=wcp` (only `WriteChunkyPixels`, as up to 0.8.20),
  `C2P=16` / `C2P=32` (fixes the width instead of measuring it), and `DEPTH=4` / `DEPTH=8` for the screen depth (so far
  only an argument). New in the archive: `Tools/C2PBench` and `Tools/C2PBench.script` measure all ways on a machine
  (see `docs/`).
- **Slow machines draw fewer cells per picture:** the animated tiles (traffic, smoke, water) step 12 times a second; on a
  slow machine with only a few pictures per second nearly every animated tile was different in every picture, and
  sending them was most of the work. Now the tiles step at most once per twice the time the last picture took. Fast
  machines keep the 12 steps a second. Emulated A3000 (68030, 25 MHz) on an ECS screen: about a quarter fewer changed
  cells per picture, 5.2 instead of 3.6 pictures per second.
- **Scrolling keeps its speed on slow machines:** holding a scroll key or resting the mouse at the edge now speeds up by
  time, not by pictures: after a short wait 8 tiles per second, after 0.9 s 16, after 1.8 s 40, the same on every
  machine. Since 0.8.20 the steps counted pictures (a tile every 4th picture, every 2nd ...), and an A500 with 8 pictures
  per second only managed 2 tiles per second, slower than 0.8.17 with the key repeat. A slow machine now moves several
  tiles in one picture (at most 6).

### Fixed
- **Too much greenery lowered the land value** (`SmoothTerrain()` in `s_scan.c`, a fault of the original code that is
  also in MicropolisCore; found by Jeff Quast, "park overflow"). Trees, parks and water raise the land value around them,
  but the sum of a block and its neighbours was stored in a byte before it was halved: from 256 on it wrapped round, so a
  district with more than about half of its tiles green counted as almost bare (135 + 135 = 270 became 14, halved 7
  instead of 135). Now greenery raises the land value as intended. In test runs (25 cities, 64 seeds, 10 years) land
  value is 2 to 10 % higher in most cities and up to 51 % in green ones (Southpac), crime 1 to 4 % lower and up to 29 %;
  population changes little. The score of very green cities can drop (Happisle -24 %), because the evaluation counts high
  land value as the "housing" problem, as in the original. The test hashes differ from 0.8.20; saved cities stay valid.
- **A single press of a scroll key did not move the map at once** (since 0.8.20): the map moved, but the picture was only
  drawn with the next change elsewhere, so on a quiet screen (paused, or on a slow RTG card) only holding the key
  scrolled. Found on an A500 with an Indivision ECS V4.
- The names shown when the mouse is over the speed buttons were shifted by one since the turtle button came in 0.8.20:
  the turtle showed "Slow", Slow showed "Medium", Medium showed "Fast", and Fast passed an empty name to the text output.
- With "Classic tool icons" on a 640x480 screen the demand display reached three lines past the end of the picture buffer
  (overwriting memory behind it) and the seven buttons were not drawn at all. When the space below the icons is too small,
  a compact demand display (30 instead of 52 pixels high, letters beside the bars) is used now, so the buttons fit; nothing
  is drawn outside the picture any more.
- Chipset screens (AGA, ECS): while the map scrolled, it showed wrong colours all over (strongest along the roads). The
  scroll blit moved one bitplane after the other, and the display showed the planes half moved for several frames. The
  screen is opened interleaved now (all planes of a line next to each other), so one blit moves all planes of a line
  together. Same speed (emulated A3000 ECS, 640x512, 16 colours: 76 ms per scroll step either way).
- The README and ReadMe asked for 2 MB of chip RAM; 1 MB is enough (checked on an emulated ECS machine with a chipset
  screen, the tile atlas and sound). The CPU must still be a 68020 or better.
- The help (English, German, Polish), README and ReadMe now explain what Options > *City animation* switches: the
  animated tiles (traffic, smoke, water, fire). With it off, the cars seemed to creep and the train kept going, which
  looked like a fault; it is the original behaviour: the cars are part of the road tiles and change only when the
  simulation finds more or less traffic, and trains, planes, ships and the helicopter belong to the simulation.
- For developers: the test option `scrollcheck` read nothing back from the screen (`ReadPixelArray` on the window's rast
  port gave only pen 0), so it reported differences that were only leftovers in its own buffer. It now reads the card's
  memory with `p96ReadPixelArray`, notes which cells differ and writes both pictures (`scroll_a.raw`, `scroll_b.raw`). With
  it, scrolling is pixel for pixel the same as a full redraw (800x600 and 640x480, right/down and, with the new option
  `scrollback`, left/up).

## 0.8.20 (27 November 2026)

Why a new release: the game speed now comes from a fixed clock and is the same on every Amiga that is fast enough, with a
new slowest speed "Turtle"; the simulation is about 1.5 times as fast on a 68030 (bit-identical results), there is no more
halt every few seconds, scrolling is about twice as fast, and there is a new city, Jössnitz.

### Fixed
- **The city name disappeared after *Save City*** (issue #6): the status line showed `? ???` or other garbage instead of the
  name. `SaveCityAs()` in the original code kept a pointer into a buffer that was gone right after saving; it now keeps its
  own copy, as loading always did. A city saved straight into a drive's root (`DH0:name.cty`) is now also named `name`.
- **Moving the file requester left black areas** (issue #5): while *Load City* or *Save City* was open, the game picture
  and the open windows behind it were not drawn again. The file requester now passes these messages on, and Micropolis
  draws the uncovered parts at once. The same for the start menu and Micropolis's other questions (quit, scenario): they
  now wait in a loop of their own that draws uncovered parts of the game at once.
- **"About Micropolis" showed only "Catalogs." in its last line** (German): the text had one line more than the panel, and
  the word wrap kept overwriting the last line. The panel holds 15 lines now, the German sentence is shorter, and a text
  that is still too long is cut off instead of overwriting the last line.

### Added
- **A new city: Jössnitz** (`cities/Jössnitz.cty`, 1944), built by Thomas Süß with this port. It ships with the game and is
  also part of the test runs. The release archive stores its name in ISO-8859-1, so the Amiga shows the umlaut.

### Changed
- **Fixed game speed from the timer.device, and a new slowest speed "Turtle".** Until now the speed depended on the
  display (a simulation step every 12th / 4th / every picture at slow / medium / fast), so it differed between 50 Hz,
  60 Hz and graphics cards, and slow was very slow (about 13 minutes per game year). Now, as in the original, a fixed
  40 Hz clock from the E clock of the timer.device drives the simulation, independent of display and CPU. A game year
  takes **20 s fast, 60 s medium, 120 s slow**, and **10 minutes as a turtle** (menu Speed, a fifth speed button with a turtle): for exhibitions and club days where a city runs all day. Trains, cars, planes, ships and the helicopter
  move on a clock of their own, 20 steps per second at every speed (before: 5 to 60 depending on the speed), and are
  drawn gliding between two steps, so they move calmly and smoothly. The animated tiles (the traffic on the roads,
  smoke, water) step on a calmer clock of their own, 12 times per second. A machine that cannot keep up runs as fast as it can, without piling up: a 68030/25 MHz with a Picasso II
  (WinUAE) reaches slow and medium and about 22 s per game year at fast; an A2000 with a 68060 and a ZZ9000 reaches all
  speeds exactly (10.0 / 5.0 / 1.67 s per game month).
- **No lost frame on busy passes**: the main loop waited for the next vertical blank after every pass. When a pass took
  longer than one video frame, that vertical blank had already gone by and it waited for the one after, so every busy pass
  took two frames. Now it waits only when the pass was quicker than a frame, but never twice in a row, so that other tasks
  still get the CPU. Since the game speed now comes from the timer.device, this gives more pictures per second (emulated
  68030 at 800x600: 10 instead of 9) without changing the speed of the city. Test option `vblwait`: wait after every pass as
  before. With `DEBUG` the log shows frames and passes per second.
- **The simulation is about 1.5 times as fast on a 68030:** the busiest parts of the original code (the traffic search of
  every zone, the scan over the map with power and road updates, the power grid, pollution/land value and population
  density) are rewritten for 32-bit 680x0 CPUs, with the same steps in the same order: the results are bit-identical to
  before (hash runs: 24 cities, 6 seeds, 10 game years each). Emulated A3000 (68030, 25 MHz), 24 simulation steps: Kobe
  8.1 -> 5.3 s, Haight 9.0 -> 6.2 s. More time is left for drawing, and "fast" comes closer to its 20 s per game year.
- **No more halt every few seconds on slow machines:** the power grid scan, which runs about every 5 seconds, took up to
  0.6 s on a 68030 for a big city, and the picture stood still meanwhile; now about 0.13 s, and no other single step takes
  more than about 0.1 s. With `DEBUG` the log names simulation steps that take longer than 80 ms.
- **Scrolling about twice as fast on slow machines:** every scroll step moved the whole picture in the copy of the screen
  in fast RAM (377 KB at 800x600), which took about half of the step on a 68030. That copy is only needed with `MERGE` > 0
  and is now left out otherwise. Emulated A3000 (68030, 25 MHz), one scroll step: 85 -> 45 ms at 800x600, 58 -> 33 ms at
  640x480. Test options for developers: `scroll=N` logs the time per step, `scrollcheck` compares the scrolled picture
  with a full redraw.
- **Scrolling with the keys speeds up like scrolling at the screen edge:** holding a cursor key or W A S D moves the map
  one tile at once, then after a short moment ever faster (a tile every 4th picture, every 2nd, every picture, then 2
  tiles), exactly as when the mouse rests at the edge. Before, held keys scrolled at the steady pace of the key repeat.
- **Speed keys in the order of the menu:** `0` pause, `1` turtle, `2` slow, `3` medium, `4` fast, with or without the
  Amiga key (up to 0.8.19: `1` slow, `2` medium, `3` fast).

## 0.8.19 (24 November 2026)

Why a new release: two more faults of the original simulation are fixed (a loaded city was counted twice, traffic on busy
roads ran over), the start menu works again, and Micropolis no longer leaves memory behind after quitting.

### Fixed
- **A loaded city was counted twice** (`DoSimInit()` in `s_sim.c`, a fault of the original code; MicropolisCore does not have it).
  Right after *Load City* the title bar showed the right population, a few seconds later twice as much, until the next yearly
  evaluation. The census was not the only thing counted twice: police and fire stations worked double, and crime, fire and
  pollution were all recalculated at once with these doubled values, so crime was far too low for the first months and the
  city grew artificially. At the next evaluation the population seemed to halve, and the score dropped sharply (Kobe 700 to
  480). Now the first evaluation sees the city as loaded. In test runs (14 cities, 64 seeds, 10 years) the score after the
  first year is about 150 points higher, residents are about 5 % fewer in the first 2 years (the artificial growth is gone)
  and the same after 10 years, funds are unchanged.
- **Traffic on busy roads**: the traffic density of a road is a byte and ran over when it passed 255 (240 + 50 = 290 was
  stored as 34), so the busiest roads kept dropping back to almost no traffic, the heavy traffic animation flickered and the
  city saw less traffic than there was. It is now always limited to 240, as in MicropolisCore.
  **This makes the game harder:** busy roads now really count. Pollution is up to 4 points higher, and cities with much traffic
  grow less: in test runs (14 cities, 64 seeds) residents are about 7 % fewer after 5 years and 6 % after 10 years (Wetcity
  -19 %, Haight -13 %), funds a few percent lower. Better road networks and rail help.
- Both fixes change how the simulation runs on, so the test hashes differ from 0.8.18. Saved cities stay valid.
- **The start menu never appeared** (Options > *Start menu at launch* had no effect since October 2026): the line that
  switches it on had slipped into the loop over the test arguments, which only runs in test runs. Now the menu (*New city,
  Load city, Scenario, Current city*) comes again at launch, but only when no city is given: a `CITY=` tooltype or a city on
  the command line opens that city directly. The program icon therefore has `(CITY=cities/haight.cty)` in brackets now, like
  the other examples; whoever keeps an old icon with `CITY=` switched on gets no start menu. The menu opens centred just
  below the status bar, and the game picture behind it is drawn again at once when it moves or closes (before, a black
  box stayed where it had been while the file requester was open).
- **About 475 KB of memory stayed allocated after quitting**, every time (at least since 0.8.17): the tile and sprite
  graphics, the tool icons, the small map tiles and the notice texts were loaded at start and never freed. Starting and
  quitting Micropolis several times made the free fast RAM shrink further each time. Now all of it is freed; in the emulator
  five runs in a row leave the free memory unchanged after the first one (the first start leaves system libraries and
  devices in memory, as every program does).
- German: the traffic report says "Helikopter Eins meldet starken Verkehr!" instead of "Himmelsbeobachter Eins".

## 0.8.18 (20 November 2026)

Why a new release: a fault of the original code in the citizens' vote is fixed, and Micropolis is now built with a new
compiler version, GCC 16 instead of GCC 6.5.

### Fixed
- **The citizens' vote on the city's problems read past the end of its table** (`VoteProblems()` in `s_eval.c`, a fault of
  the original code that is also in MicropolisCore). Every eleventh try of the vote looked at the memory behind the table, so
  the result depended on what the linker placed there. Now all tries go to the seven real problems: the problem percentages
  in the evaluation are about 7 % higher, their order stays the same. The simulation itself is almost always unchanged (11 of
  12 test runs over 5 game years were bit-identical; one differed after about 3 years by under 1 % population).

### Changed
- **New compiler version: built with GCC 16** (new Docker image of the cross compiler `sacredbanana/amiga-compiler`, up to
  0.8.17 it was GCC 6.5). Apart from the vote fix above, the simulation computes bit-identically to 0.8.17, and it matches
  the PC build exactly (4 cities, 2 seeds, 5 game years). Four new compiler warnings in the front end are fixed (`sound.c`, `eval_ui.c`, `main.c`: string lengths, no effect
  in practice).
- **The core is built with `-O2` instead of `-O1`** (without the `peephole2` pass, which miscompiled two of its files in GCC
  6.5). The simulation is 2-4 % faster on a cycle-exact emulated 68030.
- For developers: `headless <city> <steps> hash <seed> quiet` measures the time of a run; hash runs also print the problem
  votes of the evaluation.

## 0.8.17 (19 November 2026)

Why a new release: Micropolis now opens the cities of the original SimCity (Amiga and Atari ST), and a loaded city shows its
name and numbers at once.

### Added
- **Import of cities from the original SimCity** for the Amiga and the Atari ST: *Load City* (also in the start question and with `CITY=` or a
  file name on the command line) now also loads the city files of the original SimCity, such as the scenarios on its disk
  ("San Francisco", "Tokyo" ...). They are the Mac format of SimCity: a 128 byte MacBinary header (city name, type `CITY`,
  creator `MCRP`) and then exactly the data of a Micropolis `.cty` file. Micropolis takes the data part and the city name from
  the header. The load requester also shows files without a name extension. An imported city has no `.cty` name yet: *Save City*
  asks for one (it suggests `<city name>.cty`) and never overwrites the original file. The simulation core is not changed.
- **Test option `load=SECONDS,FILE`** (for developers): loads a city after that many seconds, as *Load City* does but without
  the file requester. With `DEBUG` the log now also shows each change of the status line and the screen title bar, with the
  time.

### Fixed
- **The name of a newly loaded city appeared late in the status line**, up to a minute after *Load City* (about 13 s on an
  A3000): the window was drawn again while the file requester closed, and that drawing only reaches the part the requester had
  covered, so the new status line was not shown until its text changed again (the clock). After such a refresh the status
  line, the tool palette and the demand display are now drawn once more in full.
- **The screen title bar shows a loaded city at once:** date and funds came only with the next simulation step (never while
  paused) and the population only with the first evaluation (about 16 s later on "slow"). Until that evaluation the title bar
  shows the population counted at loading.

## 0.8.16 (17 November 2026)

Why a new release: 0.8.15 made drawing faster on fast Amigas with a slow bus, but slower on a 68020/68030; 0.8.16 measures
which way is faster on each machine.

### Changed
- **RTG drawing chooses itself** (`BLIT=auto`, the new default): for the first seconds after the start Micropolis sends the
  picture once with the tile set in the graphics card's memory (0.8.15) and once with WritePixelArray, and keeps the faster
  way. The tile set wins with a fast CPU and a slow bus (68060 with a ZZ9000 in a Zorro II slot: 8-10 ms per frame instead of
  13-15 ms), but on a 68030 every single blit costs about 0.5 ms of CPU time, and there WritePixelArray is two to four times
  faster (A3000 with a Picasso IV in FS-UAE at real speed: 15-18 ms instead of 36-69 ms). `BLIT=atlas` and `BLIT=wpa` still
  choose by hand.

### Added
- **"Micropolis" public name license** (`MicropolisPublicNameLicense.md`) in the repository.
- **Reproducible test runs** (for developers): `headless <city> <steps> hash [seed]` and `headless_native` give the same state
  hashes every time, and the Amiga build and the native build give identical hashes; `tools/test/core_parity.py` compares
  them exactly (see PORTING.md). Before, the clock-seeded random numbers made every run different.

## 0.8.15 (14 November 2026)

### Changed
- **Faster drawing on RTG cards**: the tile set is kept as a bitmap in the graphics card's memory, and the card copies every
  changed tile that shows nothing else (no car, cursor, surf) itself, so its pixels no longer go over the bus. On an A2000 with a
  68060 and a ZZ9000 in a Zorro II slot (8 bit) a frame reaches the screen in 8-10 ms instead of 13-15 ms. If the card has no
  room for the bitmap, WritePixelArray is used as before (the log says so).
- **Fewer blits per frame**: runs of changed tiles with the same columns in rows one below the other go to the screen as one
  rectangle. Unchanged tiles are not sent along by default: on that machine a pixel costs about 0.55 µs on the bus and a blit
  about 70 µs, so an extra tile costs more than the saved blit.
- **Dark status line** (#49): it no longer repeats the screen title bar. The name of the city (from the file name) is on the left,
  the time of day (HH:MM, from the system clock, redrawn when the minute changes) on the right, and the last message in between.
  Date, funds, population and speed stay in the grey screen title bar.

### Added
- **ToolTypes for testing** on other cards: `BLIT=wpa|p96|chunky` (WritePixelArray for everything as before, p96WritePixelArray,
  WriteChunkyPixels) and `MERGE=n` (a rectangle may include n unchanged tiles; `-1` = as before). With `DEBUG` the log shows the
  time to send each frame to the screen, the number of blits and how many tiles the card copied itself.

## 0.8.14 (12 November 2026)

### Changed
- **Silent at Pause**: when the speed *Pause* is chosen (menu, key `0` or the button), the ambient sounds fade out and no sound
  effects play (also not the tool names or the "boing" of the speed change). They come back with any other speed. A dialog that only
  holds the simulation does not silence them.
- **Status bar** (#49): the dark status line now spans the whole screen width, from the left edge (in line with the tool palette)
  to the right end of the screen title bar.

### Fixed
- **Screen title bar at Pause**: it shows the word "Pause" instead of "Speed 0 (paused)", so that the depth gadget no longer covers the end of the bar at 640 pixels.
- **Undo / redo buttons** (#49): the arrows have a proper pointed head now (it was drawn the wrong way round, and the shaft sat one
  pixel off its centre).

## 0.8.13 (4 November 2026)

### Added
- **Six small buttons in the tool palette** (#49): below the R C I bars there are undo, redo, pause, slow, medium and fast. The
  button of the current speed is highlighted, and the name of a button shows above the icons when the mouse is over it.

### Changed
- **Screen title bar** (#49): it shows the speed as well now (version, date, funds, population, speed). The dark status line stays for the messages.

### Fixed
- **Query window** (#49): the value column starts after the longest label of the language now; in German "Kriminalität" and
  "Verschmutzung" no longer run into the values. The window is a little wider.

## 0.8.12 (1 November 2026)

### Changed
- **Screen layout** (#49): the R C I demand bars moved from the top right into the tool palette, below the last icons, with a white zero
  line (above it demand, below it too much; marked + and -). The status bar is one line now (date, funds, population, speed and the last
  message) instead of two, so the map gets one more row of tiles. The label of the tool under the mouse (name and price) and the
  icons sit 14 pixels higher.
- **Scrolling on chipset screens** (#45): back to the blitter of 0.8.10: the CPU copy of 0.8.11 was slower (the picture "jumped" and the
  animations were jerkier, as reported). The issue stays open; double buffering is the next idea.

## 0.8.11 (31 October 2026)

### Fixed
- **Speed menu without check mark** (#48): the Speed menu now shows a check mark in front of the current speed (Pause, Slow, Medium,
  Fast), also when the speed is changed with the keys 0 to 3 or by the game.
- **Scrolling under panel windows** (#42): the map no longer scrolls at the edge while the pointer is over a panel window (e.g. one
  opened from the Windows menu at the top) or up in the menu bar. At the top edge only the game status bar scrolls, not the first row
  of the map.
- **Scrolling on chipset screens** (#45): the picture is moved by the CPU (memory copy of the bitplanes) instead of the blitter. The blitter
  shift is suspected of the green flashes on real hardware (the wait for the blitter of 0.8.10 did not help).
  Not verified on real hardware.

## 0.8.10 (31 October 2026)

### Fixed
- **32 bit screens** (#43): on a card whose 32 bit mode could not be opened the program only said "cannot open the screen". It now tries
  other ways (the mode's own size, the other depth number 24/32, without the system pens) and writes the error code of every try to
  `micropolis.log` (option `debug`). Please report the log if it still fails.
- **Scrolling on chipset screens** (#45): after the blitter moved the picture the CPU wrote the new tiles into the bitplanes at once,
  which can corrupt colours (green flashes on roads) on real hardware. The program now waits for the blitter first.
  Not verified on real hardware.

### Changed
- **Autoscrolling at the top edge** (#44): the whole game status bar and the strip under it are now the scroll zone (as wished),
  not only the strip below the status bar. The dwell time of 0.3 s still keeps the way up to the menu bar quiet.

## 0.8.9 (27 October 2026)

### Added
- **Amiga chipset version, no graphics card needed** (#45): the screen mode requester at the start now also lists the chipset
  modes of at least 640x400 (e.g. *PAL:High Res Laced*, 640x512). On **AGA** machines the picture has all 256 colours; on
  **OCS/ECS** machines (16 colours) the game colours are reduced to a fixed palette of 16, built at the start from the colours
  the tile art uses most (grey, white, black and the dark blue of the panels are always in it). The panels and menus look the
  same as on RTG screens. Needs Kickstart 3.1 (graphics.library 40). Without `cybergraphics.library` the program now starts, too.
  Tested in the emulator on an A1200 (AGA) and an A3000 (ECS); real hardware not yet.
- Two screen tests (`aga`, `ecs`) in `tools/test/screens.py`.

## 0.8.8 (27 October 2026)

### Changed
- **Menus look the same on every screen depth** (#43): on 16 and 32 bit screens the menus used the system default pens (black
  background, white text, "OS 1.3 look"). The screen now gets its own system pens (black, grey, white, blue), so the menus are
  grey with black text and a highlighted title, like on palette screens and like the Workbench.
- **The tool palette is redrawn less when the mouse moves over the icons** (#30): only the label above the icons (name and
  price) is redrawn, no longer the whole palette with all icons. In the emulator profile A3000/030 a frame in which the hover
  changes every time took 6.5 ms before and 3.5 ms now. Whether this cures the jumping mouse pointer on a real 68030 has to be
  tested.

### Other
- `tools/emusys.sh` can send mouse input to the emulator (`XDO=...`), so that open menus can be photographed in tests.
- Debug options `hoverwalk` (the hover moves to another icon every frame) and `undotest`.

## 0.8.7 (27 October 2026)

### New
- **Undo / Redo** (#41): *Project > Undo* (Amiga+U) and *Redo* (Amiga+Z) take back and repeat the last 5 building actions. A road,
  rail or wire drawn with one drag is one step. Undo gives back the money the action cost and puts back only the tiles that still
  show what the action built, so what the simulation did in the meantime (a zone that grew) is not touched. A new city or a
  loaded city empties the history.
- **The sound output button has arrows** (#40): `<` goes back, `>` goes on, so that it looks like a selector.

### Changed
- **Scrolling at the edge** (#42, #44): the mouse has to stay at the edge for a third of a second before the map scrolls, so passing
  over it on the way to the menu bar does nothing; the top zone is only the strip under the status bar, not the status bar itself.
  The longer the mouse stays, the faster it scrolls (1 tile per 4 loops, then per 2, then 2 tiles per loop).
- **AHI needs less processor time** (#40): the loop chunks are twice as long and are looked after every third frame.

## 0.8.6 (26 October 2026)

### New
- **Sound through AHI** (#40): the sound window has a button *Output* that chooses the system sound (sound.datatype, Paula) or an
  AHI unit (0 to 3); it is saved. With AHI the effects and the three ambient loops are mixed by AHI: no fighting over Paula's
  channels, and a sound card with an AHI driver can be used. The 8SVX samples are read by the game itself, a loop is played as a
  stream of short chunks that follow each other without a gap (its volume follows the map within a fraction of a second). If
  `ahi.device` or the unit cannot be opened, the game stays with the system sound. Tested in the emulator (AHI 4.18 with the
  Paula driver); a real sound card is still to be tested.

## 0.8.5 (26 October 2026)

### Changed
- **City animation and world animation are separate switches** (#39): *Options > City animation* is the movement in the city itself
  (cars, smoke: the original game's animation, which looked jerky when the waves slowed the picture down), *Options > World
  animation* the surf and the wind. Both are on by default; each can be saved and switched off on its own.
- **The surf costs a fraction of the processor time** (#39): each picture of the surf is made once and then copied (a tile takes
  one 16x16 copy instead of a loop over its water pixels), the steps are 190 ms long (380 on a slow machine). In the emulator
  profile A3000/030 the time to draw a frame with the animation on dropped from about 10 ms to 2 ms.
- **The wind is visible again, but calm:** a gust lightens up to 7 of 16 bright pixels (14 was far too restless, 5 was not seen),
  the strength is worked out per 4x4 block, which is much cheaper.

## 0.8.4 (25 October 2026)

### Fixed
- **Scrolling is no longer slowed down by the animation** (#39): the surf and the wind stand still while the view scrolls and go on
  a moment after it stopped; a slow machine (a step that takes long to draw) gets half the animation speed; the surf is drawn
  from a list of the pixels it can touch instead of all 256.
- **The surf could be drawn wrongly:** the animation clock overflowed the 32 bit numbers of the Amiga, its steps became negative
  and the wave pattern read from outside its table (restless, wrong shapes). The clock is now always positive.
- **Gusts of wind are calmer** (#39): fewer lighter pixels, a wider and slower band, a colour closer to the green.
- **Menus use the "new look"** (#33): they follow the screen's pens like the Workbench (grey, 3D) instead of the 1.3 style with the
  game's colour 1 as background, which turned the highlighted entry black with unreadable text on 256 colour screens.
- **Autoscrolling at the left edge** (#34): the very left pixel columns of the screen scroll as well, not only the strip next to
  the tool palette.

### Other
- The log (option `debug`) lists the pens of the screen (`pens:`) and times the `scroll=N` test.

## 0.8.3 (25 October 2026)

### New
- **Surf along the coasts:** waves roll towards the shore and slow down on the way, their fronts follow the shape of the coast,
  they arrive in groups that drift along it, and after they break the foam runs back to sea in streaks. Quiet blues close to the
  water colour, twelve steps of 145 ms. Switched on and off with Options > Animation.
- **Gusts of wind over woods:** a slow band of lighter green passes over the trees (softly dithered, only the trees inside it are
  redrawn). Also part of Options > Animation.
- **Sound options window** (Options > Sound options...): sound on/off, ambient sounds and spoken tool names, and sliders for the
  volume of the sound effects and of the ambient sounds (saved in the preferences). The three menu items it replaces are gone from
  the Options menu.
- **Key M** opens and closes the overview map.
- **PORTING.md:** what is from the upstream code, what was replaced and what is left out on purpose (#14).

### Fixed
- **Autoscrolling** now also works at the left and the top edge of the map; the edge zones are 8 pixels wide (#34).
- **Menu colours:** the highlighted menu title and item were drawn in black on palette screens and hid the text; they are now
  readable (#33).
- **Amiga+M and Amiga+N** belong to the system (screen to back, Workbench to front): the menu shortcuts for the overview map and
  for New City are removed, the map has the key M instead (#35).
- **Ambient sounds** that stopped abruptly: a loop that has ended is started again at once, at most two loops play at the same time
  so that sound effects and announcements keep a channel, loops are not started while an effect plays, and they keep playing when
  the game is paused.

### Other
- Guides, ReadMe and README describe the new features in English, German and Polish; all new texts are translated.
- The release archive contains only the 24 original cities, and the version line of the ReadMe follows the release.

### Not verified
- The ambient sound fix and the pointer behaviour (#30) on real hardware; the speed of the surf and wind animation on a 68030.

## 0.8.2 (17 October 2026)
- The menu "Disasters" opens again on a 640 pixel wide screen (Level and Language became sub menus of Options).
- Quit asks first when the city has changed; the tax rate starts at 7 %; hovering over a tool icon redraws only the label (mouse pointer jumping on slow machines); a loaded city's options and level show in the menu check marks.

## 0.8.1 (16 October 2026)
- The simulation core is built with `-O1`: the `-O2` build ran the original code wrongly (almost no traffic, residents counted too low, demand valves stuck at their limits). Tools to compare the Amiga core with the native build.
