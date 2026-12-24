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
registers and VRAM/CGRAM/OAM ports, save states, and the full 65C816: every
opcode and addressing mode, 8/16-bit M/X, emulation and native mode, decimal
mode, interrupts, block moves, and the chip's own cycle-by-cycle bus
activity. It passes all 5,080,400 SingleStepTests 65816 tests, registers,
memory and bus cycles (tools/cpu65816test).

Next, in order:

1. PPU: BG modes 0 and 1 and sprites (most games), drawn a line at a time;
   then modes 2-7, windows, colour math, hi-res.
2. HDMA (per-line DMA; many games' effects).
3. SPC700 + DSP: sound, resampled from 32 kHz.
4. Input: X, Y, L, R in the Input menu.

The CPU only uses SNESBus::read/write/idle, so a static recompiler
(snes2cpp, like nes2cpp) can later run translated code on the same bus.
