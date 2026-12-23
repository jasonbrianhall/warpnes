WarpSNES (snes branch)
======================

The SNES core for the WarpNES front end. `source/Core.hpp` picks the core at
build time; the SDL front end, rewind, the GUI and the MS-DOS video code are
shared.

    make linux-snes          build/linux-snes/warpsnes-sdl
    make windows-snes        build/windows-snes/warpsnes-sdl.exe
    make -C msdos snes       msdos/warpsnes.exe

Where it stands: cartridge loading (LoROM/HiROM/ExHiROM, SRAM), the bus and
memory timing, DMA, the CPU's I/O registers, NMI/IRQ, joypad auto-read, PPU
registers and VRAM/CGRAM/OAM ports, save states. The 65C816 runs a game's
first instructions; everything else is reported and skipped.

Next, in order:

1. 65C816: the full instruction set, checked against a per-opcode test suite.
2. PPU: BG modes 0 and 1 and sprites (most games), drawn a line at a time;
   then modes 2-7, windows, colour math, hi-res.
3. HDMA (per-line DMA; many games' effects).
4. SPC700 + DSP: sound, resampled from 32 kHz.
5. Input: X, Y, L, R in the Input menu.

The CPU only uses SNESBus::read/write/idle, so a static recompiler
(snes2cpp, like nes2cpp) can later run translated code on the same bus.
