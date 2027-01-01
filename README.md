# WarpNES

A Nintendo Entertainment System (NES) emulator written in C++. It aims for strong real-world compatibility across a wide range of commercial games, with a clean multi-platform UI and modern quality-of-life features.

The primary frontend is **SDL2** (Linux, Windows, and an MS-DOS port via SDL3). There are also **GTK4** and legacy **Allegro 4** frontends.

> **Accuracy note:** WarpNES is not a strict cycle-accurate emulator, but timing and hardware behavior are close enough that the large majority of commercial titles run well, with only rare edge cases.  FM2 movies from different players will be out of sync.

## Features

- CPU, PPU, and APU emulation with battery-backed saves
- Broad cartridge mapper support (see below), including expansion audio (VRC6, Sunsoft 5B, Namco 163)
- Save states (F5–F8 / Shift+F5–F8) with thumbnail previews in the menu
- Rewind (see controls below)
- Fast-forward (hold Tab; 2× / 3× / 4× / Max in the Game menu)
- Slow motion (` key or Game → Slow Motion: Off → 1/2 → 1/4 speed), for shots that need precise timing such as the swing meter in NES Open; the sound slows down with the game, an octave lower at 1/2. `[input] slow_motion_joy` in warpnes.ini makes a joystick button do it too
- Auto-resume on quit (can be disabled); Ctrl+R resets
- Game Genie codes
- Zapper support (mouse as light gun; Auto/On/Off in Input menu)
- Four Score (4 players) for games like Gauntlet II and Super Spike V'Ball (Auto/On/Off in Input menu)
- WarpSNES: the Super Multitap (4 players) for games like Super Tetris 3 and Super Bomberman (Auto/On/Off in Input menu)
- WarpSNES: frame skip (Video → Frame Skip: Auto, 1, 2, 3 or Off; Auto on MS-DOS), so a slow machine or DOSBox keeps the game at full speed
- Turbo A/B (configurable rate per player)
- Keyboard + joystick/gamepad; DOS SDL build also supports Gravis GamePad Pro (GrIP)
- xBRZ scaling (SDL/GTK)
- Scanlines and CRT looks (Video > Filter in the Linux and Windows SDL builds): dark lines between the picture's lines, and for CRT also the red, green and blue stripes of an aperture-grille screen, at 2x zoom and up; cheap: a table look-up per picture pixel, and one more texture the graphics card draws over the picture
- Overscan correction: Video > Overscan crops the edges a TV hid and stretches the rest back to the 256x240 shape (Off, Top/bottom = 8 lines off the top and bottom, All edges = also 8 columns off each side), NES and SNES, in the Linux, Windows and MS-DOS SDL builds
- Screenshots: F12 saves the game's picture as a PNG (SDL builds, NES and SNES)
- Volume / mute independent of system volume
- In-game SDL menus (Game, Video, Sound, Input, Help)

## Controls (defaults)

### Player 1
| Action   | Keyboard     |
|----------|--------------|
| D-pad    | Arrow keys   |
| A        | Z            |
| B        | X            |
| Select   | [            |
| Start    | ]            |
| Turbo A  | V            |
| Turbo B  | C            |

### Player 2
| Action   | Keyboard     |
|----------|--------------|
| D-pad    | WASD         |
| A        | F            |
| B        | G            |
| Select   | O            |
| Start    | P            |
| Turbo A  | M            |
| Turbo B  | N            |

### Players 3 and 4 (Four Score)
| Action   | Player 3 keyboard | Player 4 keyboard |
|----------|-------------------|-------------------|
| D-pad    | Keypad 8 5 4 6    | (none)            |
| A        | Keypad .          | (none)            |
| B        | Keypad 0          | (none)            |
| Select   | Keypad 7          | (none)            |
| Start    | Keypad 9          | (none)            |

Players 3 and 4 play on the third and fourth joystick; their keys and buttons are set under **Input → Player 3/4**. They only reach the game while the Four Score is on: **Input → Four Score** is Auto (on for games known to use it, by the NES 2.0 header or the file name, e.g. "Gauntlet II (USA).nes"), On or Off. With the Zapper on, the Zapper keeps port 2. SDL builds only (Linux, Windows, MS-DOS); the GTK and Allegro front ends stay at two players.

Joystick support is available on the SDL builds. Turbo rates (30 / 15 / 10 / 7.5 Hz) are set per player under **Input → Player 1/2**. On a typical SNES-style pad, Turbo A/B default to the buttons corresponding to X/Y.

### Hotkeys
| Key / Pad        | Action                                              |
|------------------|-----------------------------------------------------|
| Esc              | Menu (pauses the game)                              |
| F5–F8            | Save state slots 1–4                                |
| Shift+F5–F8      | Load state slots 1–4                                |
| Backspace        | Rewind menu                                         |
| `\`              | Rewind 5 seconds                                    |
| L1 (pad)         | Rewind menu                                         |
| L2 (pad)         | Rewind 5 seconds                                    |
| L+R held 1 s     | WarpSNES: rewind menu (Input → Hold L+R to Rewind)  |
| F10              | WarpSNES: statistics, where each frame's time goes  |
| Tab (hold)       | Fast-forward                                        |
| ` (left of 1)    | Slow motion: 1/2, 1/4, then normal speed again      |
| Ctrl+R           | Reset                                               |
| Ctrl+P           | Pause                                               |
| Ctrl+= / Ctrl+-  | Volume up / down                                    |
| Ctrl+M           | Mute                                                |
| F11              | Fullscreen (Linux, Windows; in the menus too)       |
| F12              | Screenshot (PNG; also Game → Screenshot)            |
| Alt+X            | Quit                                                |

Quitting normally saves progress so the game resumes next time. Turn this off with **Game → Resume at Start**, or use Ctrl+R to start over.

On Linux and Windows the game pauses while its window is in the background (another window has the focus) and carries on when you come back. Turn this off with **Game → Pause in Background**.

The mouse cursor hides during play and reappears when you move the mouse.

Screenshots (F12) are the game's picture as a PNG, at the size the game draws it (256×240; with Video → Overscan on, without the cropped edges), without the menus. They go in a `screenshots` folder next to the save states (`~/.config/warpnes/screenshots` on Linux, `%APPDATA%\WarpNES\screenshots` on Windows), named after the game and the time, such as `Super Mario Bros-20261229-104512.png`. On MS-DOS they go in the folder WarpNES was started from, as `SUPE0001.PNG`, `SUPE0002.PNG` and so on. To use another folder, set `screenshot_folder` under `[general]` in `warpnes.ini` (`warpsnes.ini` for WarpSNES).

## Building

### Linux (recommended: Makefile)

```bash
make                # SDL + Allegro + GTK4 + NSF player
make linux-sdl      # SDL only → build/linux-sdl/warpnes-sdl
make linux-gtk4
make linux-allegro  # legacy
make linux-nsf      # NSF player
make help           # full target list
```

Optional window title:

```bash
make linux-sdl TITLE="My NES"
```

Dependencies (Ubuntu/Debian style):

```bash
make install-deps   # or install libsdl2-dev, libgtk-4-dev, allegro4-dev, etc.
```

### Windows

**MSVC + CMake (used by CI, produces a static SDL2 binary):**

```bash
# With vcpkg (see vcpkg.json)
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=.../vcpkg.cmake
cmake --build build --config Release
```

**MinGW cross-compile from Linux:**

```bash
make windows-sdl    # also windows-gtk4, windows-nsf
```

### MS-DOS

Two options:

1. **SDL version (preferred)** – full menus, VESA/VGA, Sound Blaster, joysticks/Gravis, same UI as the desktop SDL build:

   ```bash
   cd msdos
   make            # DJGPP on PATH, or Docker
   make dist       # package for a DOS machine
   ```

   See [`msdos/README.md`](msdos/README.md) for video modes, Gravis GrIP, Zapper, and requirements (486+/Pentium recommended, 16 MB RAM).

2. **Legacy Allegro 4 DOS build:**

   ```bash
   ./build_dos.sh  # requires Docker
   ```

### WarpSNES (SNES emulator)

WarpSNES is the SNES emulator built from this tree: the same SDL front end
(menus, save states, rewind, fast-forward) with the SNES core in
`source/SNES`. It builds alongside WarpNES and doesn't change the NES builds.

| Platform | Command | Output |
|----------|---------|--------|
| Linux | `make linux-snes` (or `make snes`) | `build/linux-snes/warpsnes-sdl` |
| Windows, MinGW cross-compile | `make windows-snes` | `build/windows-snes/warpsnes-sdl.exe` |
| Windows, MSVC + vcpkg | `cmake -S . -B build-snes -A x64 -DWARPSNES=ON -DCMAKE_TOOLCHAIN_FILE=.../vcpkg.cmake`<br>`cmake --build build-snes --config Release` | `build-snes/Release/WarpSNES.exe` |
| MS-DOS | `make dos-snes` (or `cd msdos && make snes`) | `msdos/warpsnes.exe` |
| MS-DOS folder for a DOS machine | `make dos-snes-dist` | `msdos/build/dist/WARPSNES` |

The dependencies are the same as for the SDL build of WarpNES (SDL2; DJGPP
or Docker for MS-DOS). `make help` lists every target.

```bash
./build/linux-snes/warpsnes-sdl game.sfc
# Windows: WarpSNES.exe game.sfc (MSVC) or warpsnes-sdl.exe game.sfc (MinGW)
# DOS:     WARPSNES.EXE GAME.SFC
```

**Four players** (the Super Multitap): players 3 and 4 play on the third
and fourth joystick, with no keys unless you give them some under
**Input → Player 3/4**. They reach the game while **Input → Multitap** is on:
Auto turns it on for games known to take four players, by the file name or
the ROM's own title (Super Tetris 3, Super Bomberman, Secret of Mana, NBA Jam
and so on; `[input] multitap` in warpsnes.ini), or it can be On or Off. Pad 2
goes through the Multitap's first port, so two-player games are the same.

**Frame skip** (Video → Frame Skip, `[video] frame_skip` in warpsnes.ini):
Auto skips drawing frames while the game is behind time, up to 4 in a row,
so the game keeps its speed and shows fewer frames instead of slowing down;
1, 2 or 3 skip that many after each frame drawn; Off draws them all. A
skipped frame plays the same (the game, the sound and the timing all run);
only its picture isn't drawn or shown. It's Auto on MS-DOS and Off
elsewhere; fast forward and slow motion draw every frame they show.

**Statistics** (F10, or Help → Statistics): where each frame's time goes, in
milliseconds and percent, updated every second in the top left corner: the
game's code (CPU), DMA/HDMA, the PPU (backgrounds, mode 7, sprites, windows,
and mixing the layers: priorities, colour math, brightness), the SPC700, the
sound DSP and a cartridge chip, then the front end's own time, how many
pieces of lines a frame draws for changes partway along a line (mid-line) and
how many background lines are the same as the frame before (kept). The same
numbers go into `snesstat.txt` in the settings folder, a line a second. It's
off at every start. On the desktop a second thread looks at what's running
about every 30 µs, so it costs the game nothing; on MS-DOS the clock is read
at each change (the TSC where the CPU has one). Off, it's a test of a flag
where each part starts; a build with `-DSNES_NO_STATS` has none of it.

## Usage

```bash
./warpnes-sdl game.nes
# or on Windows: WarpNES.exe game.nes
# or on DOS:    WARPNES.EXE GAME.NES
```

Without a ROM argument the SDL builds open a file browser.

NSF player:

```bash
./warpnes-nsf track.nsf
```

## Supported mappers

Core mappers (implemented in the main emulator):

| Mapper | Board   | Notes                                      |
|--------|---------|--------------------------------------------|
| 0      | NROM    | Solid                                      |
| 1      | MMC1    | Very good compatibility                    |
| 2      | UxROM   | Playable; occasional sprite edge cases     |
| 3      | CNROM   | Solid                                      |
| 4      | MMC3    | Strong support for most titles             |
| 9      | MMC2    | Boots major titles (e.g. Punch-Out!!)      |
| 40     | (SMB2j) | Supported                                  |
| 66     | GxROM   | Solid (e.g. Super Mario Bros. / Duck Hunt) |
| 118    | TxSROM  | Supported                                  |
| 119    | TQROM   | Supported                                  |

Additional mappers (see `source/Emulation/Mappers.cpp` / `Mappers.hpp`): many discrete boards (11, 13, 30, 34, 70–72, 78–79, 86–89, 92–94, 97, 113, 140, 152, 180, 184–185, 228, 232, …), Konami VRC1/2/4/6/7 (21–25, 75, etc.), MMC5, and others. Expansion audio is implemented for VRC6, Sunsoft 5B, and Namco 163 (VRC7 FM is not emulated).

Coverage is broad and growing; a small number of highly obscure or extremely timing-sensitive boards may still have issues.

## Notes & current limitations

- Timing is very close for the vast majority of commercial software; a few edge cases (certain IRQ-heavy or sprite-evaluation-heavy scenes) can still show minor glitches.
- Zapper works for light-gun games when enabled.
- The Allegro frontend is legacy and not recommended for new use; prefer the SDL builds.

## Configuration

Settings are stored next to the executable (or under `%APPDATA%\WarpNES` for the Windows installer build). On DOS the main file is `WARPNES.INI`. Key areas:

- Input (keys, joystick buttons, turbo rates, Zapper, Four Score)
- Video (scale, filter, display mode on DOS)
- Sound (volume, mute)
- Game (fast-forward speed, resume behavior, pause in background)

## Releases

Every push to `main` builds and publishes a GitHub release (date-based tags such as `2026.12.18a`) containing the following. Each one has both WarpNES and WarpSNES:

- **WarpNES-Windows-x64.msi** – installer (Start Menu + optional desktop shortcuts for both)
- **WarpNES-Windows-x64-Portable.zip** – portable `WarpNES.exe` and `WarpSNES.exe`
- **WarpNES-DOS.zip** – MS-DOS / FreeDOS build (`WARPNES.EXE` and `WARPSNES.EXE` with CWSDPMI embedded)

Silent MSI install:

```
msiexec /i WarpNES-Windows-x64.msi /quiet /norestart
msiexec /i WarpNES-Windows-x64.msi /quiet /norestart DESKTOP_SHORTCUT=0
```

## License

MIT License – see [LICENSE.md](LICENSE.md).

Copyright (c) 2025 Jason Hall.

Original games remain the property of their respective copyright holders. Use only ROMs you own.

---

*"Emulation is hard. Accurate emulation is harder."*
```
