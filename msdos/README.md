WarpNES (SDL version) for MS-DOS
================================

This is the SDL build of WarpNES (source/SDLMainWindow.cpp), built for MS-DOS
as a 32-bit protected-mode (DPMI) program on SDL3, whose DOS port provides the
video (VESA and VGA), the Sound Blaster, the keyboard and a gameport joystick.

It is separate from the Allegro 4 DOS build (../build_dos.sh, dos_main.cpp).

The build setup (SDL3 with its DOS port, the generated SDL config headers,
CWSDPMI and the Makefile layout) is copied from SDLPoP-DOS's msdos/ folder.


Running it
----------

    C:\WARPNES> WARPNES.EXE GAME.NES
    C:\WARPNES> WARPNES.EXE GAME.NES > LOG.TXT   keep the messages (video mode, ROM info)

The DPMI host (CWSDPMI) is built into the EXE; under Windows 9x or with
HDPMI32 loaded, that one is used instead.

Requirements:

  * 486DX or better; realistically a fast Pentium (the emulator is not light).
    In DOSBox, `cycles=max`. WarpSNES skips drawing frames while it's behind
    (Video > Frame Skip, Auto on DOS), so the game keeps its speed on a
    machine that can't draw every frame.
  * 16 MB of RAM or more. Rewind keeps as many snapshots as the free
    memory holds (a WarpSNES one is about 260 KB), so more RAM, such as
    `memsize=32` in DOSBox, gives a longer rewind.
  * VGA. A VESA BIOS (or UniVBE) gives hicolor modes; without one the
    emulator runs in VGA mode 13h, 256 colours.
  * Optional: Sound Blaster (1.x/2.0, Pro, 16) or compatible, with the BLASTER
    environment variable set (e.g. `SET BLASTER=A220 I7 D1 H5 T6`).
  * Optional: gameport joystick, or one or two Gravis GamePad Pros in GrIP
    mode (see Joysticks below).


Video modes
-----------

By default the emulator picks the smallest hicolor (VESA) mode the 256x240
NES picture fits in twice over -- normally 640x480 -- and draws it doubled,
with sharp pixels. If there is none, the smallest hicolor mode it fits in
(e.g. 320x240), and with no VESA hicolor modes at all, VGA mode 13h
(320x200: the top and bottom 20 lines, mostly overscan, are cut off).

16-bit modes are the fastest: the emulator's frames are already RGB565.

To choose, set WARPNES_VIDEO to WIDTHxHEIGHTxBITS before starting:

    SET WARPNES_VIDEO=320x240x16     least to copy (fastest on slow machines)
    SET WARPNES_VIDEO=640x480x16     picture doubled
    SET WARPNES_VIDEO=320x200x8      VGA mode 13h


Keys
----

The same as the SDL build elsewhere. Default controls: arrows, X = A,
Z = B, [ = Select, ] = Start, V = Turbo A, C = Turbo B; player 2 on
WASD / K / J / U / I, M = Turbo A, N = Turbo B; the first two joysticks for
players 1 and 2. Change them in the Input menu.

Turbo A and Turbo B press and release A or B by themselves while held;
the speed (30, 15, 10 or 7.5 presses a second) is set per player in the
Input menu.


Joysticks
---------

An analog gameport stick on joystick A (buttons 1-4). Or a Gravis GamePad
Pro with its switch on GrIP, on joystick A or B (two on a Y cable, one per
player): all ten buttons and the D-pad, read digitally. It's found at
startup; `SET WARPNES_GRIP=0` skips the check. Its buttons are numbered
0 yellow (bottom), 1 green (right), 2 red (left), 3 blue (top), 4 L1,
5 R1, 6 L2, 7 R2, 8 Select, 9 Start, so the defaults give NES A on green,
NES B on yellow, Turbo A on blue, Turbo B on red, Select and Start on its
own. Under vmdos, `gravis=A` (or `gravis=AB`, or G
in VMJOY) makes a USB pad a GamePad Pro; with a SNES-style pad, NES A and
B land on the pad's A and B, and Turbo A and B on its X and Y.

Light-gun games (Duck Hunt, Hogan's Alley, Wild Gunman, ...) use the mouse
as the Zapper: move it to aim, left button to fire. Input > Zapper is Auto
(on for light-gun games, recognised by file name), On or Off.

    Esc            menus (the game is paused while they are up)
    Ctrl+O         load a game
    Ctrl+R         reset
    Ctrl+P         pause
    F5-F8          save state 1-4 (Shift+F5-F8: load)

Without a game on the command line, WARPNES.EXE starts in the game browser.


Menus
-----

NESticle-style: a menu bar with drop-down menus and windows, used with the
mouse or the keyboard (arrows, Enter, Esc). The mouse pointer only shows
while the mouse is in use; moving it also shows the menu bar for a moment
without stopping the game.

  File > Load Game   browse folders and drives for .nes files; long file
                     names where DOS has them (Windows 9x, DOSLFN; SET LFN=N
                     turns them off), short names otherwise
  Game               reset, save and load states
  Video > Display Mode  switch between the VESA/VGA modes the card has
  Video > Overscan   crop the edges a TV hid, the rest stretched back to
                     the full picture: Off, Top/bottom (8 lines off the top
                     and bottom) or All edges (also 8 columns off each side)
  Input > Player 1/2    keys and joystick buttons: click a button (or move
                     to it with the arrows and press Enter), then press the
                     key or joystick button; right-click or Del clears it.
                     Turbo speed: click to step through the rates

The display mode, controls and game folder are kept in WARPNES.INI next to
WARPNES.EXE (the WARPNES_VIDEO variable still overrides the mode).

Save states use 8.3 names (SAVE1.SAV, ...); the settings file smbc.conf is
SMBC.CON on plain DOS.


Building
--------

Everything is in this folder; no CMake, nothing is downloaded. The compiler
is a DJGPP cross compiler on the PATH (`i586-pc-msdosdjgpp-gcc`/`g++`;
prebuilt ones: https://github.com/andrewwutw/build-djgpp/releases) when there
is one, otherwise the `djfdyuruiry/djgpp` Docker image (pulled
automatically). Force either with `make DOCKER=1` / `make DOCKER=0`. Plus
GNU make.

    cd msdos
    make                  # SDL3 (into build/libSDL3.a), the emulator, warpnes.exe with CWSDPMI inside
    make run ROM=SMB.NES  # play it in DOSBox (ROM in this folder), this folder as C:
    make dist             # build/dist/WARPNES: the files to copy to a DOS machine
    make clean

WarpSNES, the SNES emulator, from the same folder (from the top folder:
`make dos-snes` and `make dos-snes-dist`):

    make snes                      # warpsnes.exe
    make run SNES=1 ROM=GAME.SFC   # play it in DOSBox
    make snes-dist                 # build/dist/WARPSNES

`make msdos_original` makes a warpnes.exe that needs CWSDPMI.EXE (copied
next to it) or another DPMI host.

What is here:

  * SDL3/ -- the complete SDL3 source (https://libsdl.org, commit 4ca1b1c),
    which includes the DOS port, with SDLPoP-DOS's small fixes to it (marked
    "SDLPoP-DOS": keyboard and Sound Blaster interrupt handlers not chained to
    the BIOS, the mouse driver polled at most 100 times a second, a
    performance counter that never goes backwards), and one of ours
    (marked "WarpNES-DOS"): src/timer/dos/SDL_systimer.c uses the CPU's
    time-stamp counter as the clock (Pentium and later; calibrated once
    against INT 1Ah) instead of uclock(), and SDL_Delay() idles with the
    DPMI yield call. uclock() depends on the BIOS tick at 0040:006C, which
    only advances when IRQ0 reaches the real-mode handler; under a
    hypervisor such as vmdos on real hardware that can stall while the
    program runs, freezing SDL_GetTicks() and hanging SDL_Delay(). A 486
    (no TSC) still uses uclock(). Also src/joystick/dos/SDL_sysjoystick.c:
    gameport axes are timed with that clock (in microseconds) instead of
    uclock(), each axis reports the median of its last three readings, the
    centre is the median of the first five, and the range (starting at a
    standard stick's 24-1124 us) only widens when a new extreme is seen
    twice running; one bad reading (which uclock() produced under vmdos)
    used to wreck the calibration and send the stick haywire. The same file
    reads Gravis GamePad Pros in GrIP mode: the 24-bit packet each streams
    on its two button lines (A: port bits 4 clock, 5 data; B: 6, 7), a bit
    taken when the clock falls, as ZSNES and Linux's grip.c read it, and
    waited for read by read rather than timed, since under vmdos the stream
    moves on with each read of the port. The Makefile
    compiles the files SDL's own build uses for DJGPP.
  * sdl3-config/ -- SDL_build_config.h and SDL_revision.h, which SDL's CMake
    would generate; made once for DJGPP.
  * cwsdpmi/ -- CWSDPMI r7 by Charles W. Sandmann (binaries, source and
    documentation), the DPMI host. CWSDSTUB.EXE is put in front of the program.
  * compat/SDL2/SDL.h and sdl2_compat.c -- WarpNES is written for SDL2; SDL3
    is the one that runs on DOS. compat/ is first on the include path, so the
    sources' `#include <SDL2/SDL.h>` gets the SDL2 names WarpNES uses mapped
    onto SDL3 (events, joysticks/game controllers, and the SDL2-style audio
    callback device).

How it fits together, in ../source:

  * SDLMainWindow.cpp -- on DOS (`#ifdef __DJGPP__`) there is no SDL
    renderer: the window is the whole screen, and each frame from
    WarpNES::render16() goes to DOSVideo.cpp. It also includes
    SDL3/SDL_main.h, which on DOS sets up the near pointers SDL needs.
  * DOSVideo.cpp -- picks the video mode and puts the RGB565 frame straight
    onto the screen surface (whole-number scaling; 15/16/24/32-bit modes;
    a palette built as colours appear for mode 13h).
  * Emulation/ControllerSDL.cpp -- one line for SDL3's key event layout.

Everything else is the same emulator source the Linux and Windows SDL builds
use; the existing `__DJGPP__` code paths (8.3 save names, no std::mutex) apply.
