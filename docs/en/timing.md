# The game clock

## The problem

Up to 0.8.19 the speed of the city depended on the display. The main loop waited for the vertical blank, and the
simulation ran on every 12th, 4th or every pass (slow, medium, fast). So the speed differed between a 50 Hz PAL screen,
a 60 Hz NTSC screen and a graphics card, and "slow" took about 13 minutes per game year.

The original X11 version calls the simulation from a 25 ms timer: 40 times per second, independent of the display.
The core itself brakes the slower speeds (it runs a step on every 5th call at slow, every 3rd at medium).

## A fixed 40 Hz clock from the timer.device

Since 0.8.20 the game reads the E clock of the timer.device (`ReadEClock()`, about 709 kHz on PAL machines) on every pass
of the main loop. It works out how many 25 ms ticks have passed and owes the simulation that many calls of `sim_loop()`.

The speed levels give the share of those calls that run a simulation step (per 400 calls: 0 pause, 64 turtle, 320 slow,
384 medium and fast; then the core's own brake applies). Targets per game year:

| Speed | Game year | Game month |
|---|---|---|
| Turtle | 10 min | 50 s |
| Slow | 120 s | 10 s |
| Medium | 60 s | 5 s |
| Fast | 20 s | 1.67 s |

The turtle is the core's slow speed with an extra divider in the front end. It was added for exhibitions and club days,
where a city runs all day.

The game has its own `TimerBase` (`#define TimerBase mp_timer_base` in `main.c`), because the C library keeps one of its
own.

## Catching up, and when not to

A machine that draws slowly gets fewer passes per second than the clock asks for. The calls it owes are kept as a backlog
(`sim_due`) and run in the next passes, with a budget of 60 ms of simulation time per picture, so that the picture still
moves.

A first version dropped everything that did not fit into the budget. One expensive step (a big scan) then cost all the
calls behind it, and slow and medium ran 20 % too slow on a 68030. Now the backlog carries over to the next picture, up
to 12 calls (0.3 s). A machine that is more than 0.3 s behind cannot keep up anyway; it runs as fast as it can instead of
piling up work.

Measured: an A2000 with a 68060 and a ZZ9000 reaches all speeds exactly (10.0 / 5.0 / 1.67 s per game month). A 68030 at
25 MHz with a Picasso II (WinUAE) reaches slow and medium, and about 22 s per game year at fast.

## Vehicles and animated tiles

At 40 steps per second trains, cars, planes and the helicopter moved too fast. They now move on a clock of their own:
20 steps per second at every speed (`OBJ_HZ`). Between two steps the picture places each vehicle between its old and new
position (`glide_pos()`), so they move smoothly even when the picture rate is higher than 20.

The animated tiles (traffic on the roads, smoke, water) step 12 times per second (`TILE_HZ`). At 20 the traffic looked like
"sprinting ants".

On a slow machine this is too much: with only a few pictures per second nearly every animated tile is different in every
picture, and sending them is most of the work (an A500 with a 68030 on an ECS screen changed about 170 cells per picture,
an A2000 with a 68060 about 40). So the gap between two tile steps is at least twice the time the last picture took.
Fast machines keep their 12 steps; an emulated A3000 (68030, 25 MHz) on an ECS screen draws about a quarter fewer cells
per picture and gets 5.2 instead of 3.6 pictures per second. Locking the window's layer once per picture instead of once
per rectangle was also tried: about 4 %, within the noise, so it was left out.

## The vertical blank

The main loop used to wait for the next vertical blank after every pass. A pass that took longer than one video frame
missed that blank and waited for the one after, so every busy pass took two frames. Now it waits only when the pass was
quicker than a frame, and never twice in a row, so that other tasks still get the CPU. The test option `vblwait` brings
back the old behaviour. With the speed coming from the timer.device, this gives more pictures without changing the speed
of the city (emulated 68030 at 800x600: 10 instead of 9 per second).

[Deutsche Fassung](../de/timing.md)
