WarpSNES (snes branch)
======================

The SNES core for the WarpNES front end. `source/Core.hpp` picks the core at
build time; the SDL front end, rewind, the GUI and the MS-DOS video code are
shared.

    make linux-snes          build/linux-snes/warpsnes-sdl
    make windows-snes        build/windows-snes/warpsnes-sdl.exe
    make -C msdos snes       msdos/warpsnes.exe

Where it stands: cartridge loading (LoROM/HiROM/ExHiROM, SRAM, the DSP-1, the S-DD1, the Cx4, the Super FX, the SA-1,
the DSP-2/3/4, ST010, ST011, SPC7110, OBC1 and S-RTC), the bus and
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

Video (PPU.cpp), drawn a line at a time: BG modes 0-7 (2/4/8 bpp, 8x8 and
16x16 tiles, 32/64-tile maps, scrolling, mosaic, offset-per-tile in modes
2, 4 and 6, direct colour), mode 7 with its matrix, wrap/clip modes and
EXTBG, sprites (all OBSEL sizes, 32 per line and 34 tiles per line with
the $213E flags, priority rotation), both windows with their logic for
each layer and for colour math, main and sub screens, colour math (add,
subtract, half, sub screen or fixed colour, clip to black), brightness and
forced blank. Hi-res (modes 5 and 6, pseudo hi-res) is drawn 512 wide and
each pair of pixels averaged into the 256-wide picture; interlace (448
lines in modes 5 and 6, half-height sprites with OBJ interlace) the same
way, both fields averaged into the 224 lines. A line is drawn at H = 276;
a register write while it's on its way out (from H = 22) first draws the
part already sent with what it had, so mid-line changes (a palette change
halfway along, a scroll) show from where they happen.

The DSP-1 math chip (DSP1.cpp; Super Mario Kart, Pilotwings and about a
dozen others): every command, worked out from what it computes (rotation,
projection, the mode 7 matrix for each line) rather than by running the
chip's own program, so results can be off from the real chip in the last
bit or so. HiROM boards have it at $00-$1F:$6000-$7FFF, LoROM ones at
$30-$3F:$8000-$FFFF (or $60-$6F:$0000-$7FFF past 1 MB). Cartridges with the
DSP-2, DSP-3 or DSP-4 (Dungeon Master, SD Gundam GX, Top Gear 3000) or
another chip still load without it.

The S-DD1 (SDD1.cpp; Street Fighter Alpha 2 and Star Ocean): the chip
that decompresses graphics as a DMA reads them. $4800 and $4801 arm DMA
channels for it; it keeps the source address and size the game writes to
$43x2-$43x6, and when an armed channel reads that address in $C0-$FF it
gets the next decompressed byte instead of the ROM byte. Its bank
registers ($4804-$4807) map 1 MB of ROM each onto $C0-$CF, $D0-$DF,
$E0-$EF and $F0-$FF; $00-$3F/$80-$BF:$8000-$FFFF are the first 2 MB.
The decompressor (bit planes, context model, 33 probability states,
Golomb-coded runs) gives the same bytes as bsnes's on 20 million bytes of
test streams in every header mode, and Street Fighter Alpha 2 plays.

The Cx4 (Cx4.cpp; Mega Man X2 and X3): Capcom's chip that builds the
sprite table from object lists, turns and scales sprites, draws the
wireframes and does the trigonometry. Like the DSP-1 it is done from what
each command computes, so neither the chip's program nor its data ROM is
needed. It sits at $00-$3F/$80-$BF:$6000-$7FFF: 3 KB of RAM at $6000, a copy
from ROM started by $7F47, a command run by $7F4F (page in $7F4D), and its
parameters and results from $7F80. The commands give the same results as
snes9x's version on 50,000 random cases each, apart from the 3D turns, which
can be a unit off where snes9x's shorter pi rounds the other way.

The Super FX (SuperFX.cpp; Star Fox, Stunt Race FX, Yoshi's Island,
Doom, Vortex, Dirt Trax FX, Winter Gold): the chip's own RISC CPU, run
instruction by instruction from the game's ROM or its RAM, with the
instruction cache, the ROM and RAM buffers, PLOT/RPIX's pixel caches and
roughly the right clocks for each, following ares's GSU (ISC licence, noted
in the file). It runs behind the console and catches up whenever the
console touches the cartridge and at each frame-loop event. Registers at
$3000-$34FF; ROM at $00-$3F:$8000-$FFFF and $40-$5F in 64 KB banks; RAM at
$70-$71 (its first 8 KB also at $6000-$7FFF), its size from the extended
header or 32 KB, saved when the board has a battery. While it runs, the
console reads its interrupt vectors from a fixed table (into work RAM) and
open bus from its RAM, and its STOP raises the console's IRQ unless CFGR
masks it. Star Fox plays a Corneria run and Yoshi's Island its first level;
the RAM Yoshi's Island's chip draws into matches snes9x's byte for byte.

The SA-1 (SA1.cpp; Super Mario RPG, Kirby Super Star, Kirby's Dream
Land 3, ...): a second 65C816 at 10.74 MHz, the same CPU65816 code on its
own bus (CPU65816T is a template on the bus). Its 2 KB I-RAM, the battery
RAM it shares with the console (BW-RAM, with its bitmap view), the Super MMC
ROM bank switcher, the multiplier/divider and sum of products, the
bit-stream reader, the H/V timer, its DMA and both kinds of character
conversion, and the interrupts both ways, including the console's NMI and
IRQ vectors it can replace, follow ares's sfc/coprocessor/sa1 (ISC licence,
noted in the file). It runs behind the console like the Super FX, catching up
when the console touches its registers, I-RAM, BW-RAM or ROM data (not its
opcode fetches) and at each frame-loop event; a cycle is 2 master clocks,
BW-RAM 4, and the waits when both chips want the same memory are left out.
Registers at $2200-$23FF, I-RAM at $3000-$37FF, BW-RAM at $6000-$7FFF and
$40-$4F, ROM at $00-$3F/$80-$BF:$8000-$FFFF and $C0-$FF. Super Mario RPG
plays its intro, its demo, and a new game into Bowser's Keep and the first
battle.

The NEC DSP chips (NECDSP.cpp): the uPD77C25 on the DSP-2 (Dungeon
Master), DSP-3 (SD Gundam GX) and DSP-4 (Top Gear 3000) boards and the
uPD96050 on Seta's ST010 (F1 ROC II) and ST011, run at the level of their
instructions, an instruction a cycle (7.6, 11 and 15 MHz) behind the
console. Checked instruction by instruction against ares's uPD96050 core on
2.4 million random instructions. Their program is in the chip, not the
game, so it isn't included: dsp2.rom, dsp3.rom, dsp4.rom, st010.rom or
st011.rom (program then data, low byte first; or name.program.rom and
name.data.rom) next to the game, in the settings folder or in
$SNES_FIRMWARE_DIR. Without it the game won't get far, and WarpSNES says so.

The SPC7110 (SPC7110.cpp; Tengai Makyou Zero, Momotarou Dentetsu Happy,
Super Power League 4): its data ROM windows and port, the multiplier and
divider, and its graphics decompressor (checked against snes9x's on 1.5
million bytes of random streams in all three modes), plus the RTC-4513
clock of Tengai Makyou Zero. The OBC1 (OBC1.cpp; Metal Combat) and the
S-RTC clock (SRTC.cpp; Daikaijuu Monogatari II). The clocks start from the
computer's time, go by with the game and are kept after the battery RAM
in the .srm (16 bytes); SNES_RTC_TIME (seconds since 1970) fixes the start.
Not done: the ST018 (an ARM chip), the Super Game Boy and the Satellaview.

HDMA: every channel starts the frame not ended, as on the console, so one
the game turns on partway down the screen runs from the table address and
line counter it has. Yoshi's Island turns its HDMA on at line 12 (its title
and the intro's text needed it).

Timing (WarpSNES::update, Bus.cpp): each line is 1364 master clocks; the
H/V timer IRQ fires at HTIME/VTIME, DRAM refresh holds the CPU for 40
clocks, then the line is drawn and HDMA runs (direct and indirect tables,
all transfer modes). $4212 has the vblank, hblank and auto-read bits,
$2137 and $4201 latch the real H/V counters. Vblank starts between
instructions, but a $4210 read by the instruction under way when it's due
sees the NMI flag (and clears it), and the NMI still comes after it, as on
the console: Street Fighter Alpha 2 waits for vblank on $4210 with NMI on,
and would otherwise wait for ever.

Controls: the SNES build's Input menu has the twelve pad buttons on its
first page (X, Y, L and R as well as the NES ones) and turbo and rewind on
the second ("More..."). A SNES-style USB pad gets B 0, A 1, Y 2, X 3, L 4,
R 5, Select 8, Start 9 by default; rewind is on Backspace and Backslash.
Players 3 and 4 play through the Super Multitap in port 2 (SNESBus: WRIO
bit 7 picks pads 2+3 or 4+5 on the port's two data lines, the auto-read
fills JOY2/JOY4 from them, and with the latch held line 2 reads 1, which is
how games find it); it's off unless the Input menu turns it on.

tools/snes-run runs a ROM without the front end: it saves screenshots and
frame hashes, and can hold buttons (snes-run game.sfc -f 600 -s 600 a.png
-h -p 300:10:S).

Next: the Super Scope and mouse.

The CPUs only use their bus's read/write/idle, so a static recompiler
(snes2cpp, like nes2cpp) can later run translated code on the same buses.
