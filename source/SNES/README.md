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

Sound (APU): the SPC700 (SPC700.cpp, every opcode with its bus cycles; passes
all 256,000 SingleStepTests spc700 tests, tools/spc700test), its bus with the
IPL boot ROM, the three timers and the four ports to the main CPU
(SPCBus.cpp), and the S-DSP (DSP.cpp): BRR decoding, gaussian interpolation,
pitch modulation, noise, ADSR and GAIN envelopes, key on/off, and echo with
its FIR filter. The SPC700 catches up with the main CPU when the CPU touches
a port and at the end of each frame. The DSP runs a sample at a time (32 kHz)
and the APU resamples it to the device's rate: 16-bit stereo in the SDL
front end, or 8-bit mono where the device won't open that.
tools/apu-test uploads a program through the IPL ROM and checks the timers
and the pitch of the sound it plays.

Next, in order:

1. PPU: BG modes 0 and 1 and sprites (most games), drawn a line at a time;
   then modes 2-7, windows, colour math, hi-res.
2. HDMA (per-line DMA; many games' effects).
3. Input: X, Y, L, R in the Input menu.

The CPUs only use their bus's read/write/idle, so a static recompiler
(snes2cpp, like nes2cpp) can later run translated code on the same buses.
