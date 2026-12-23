#ifndef CORE_HPP
#define CORE_HPP

/*
 * Which emulator core the front end (SDLMainWindow, Rewind) runs: the NES
 * core by default, the SNES core when WARPSNES is defined (make linux-snes,
 * win-snes, or msdos/ make snes). Both have the same outside: loadROM,
 * update, render16, audioCallback, the controllers and save states.
 */

#ifdef WARPSNES
#include "SNES/WarpSNES.hpp"
#include "SNES/Cheats.hpp"
typedef WarpSNES EmuCore;
#define CORE_ROM_EXTENSIONS { ".sfc", ".smc", ".swc", ".fig" }
#else
#include "Emulation/WarpNES.hpp"
#include "Emulation/GameGenie.hpp"
typedef WarpNES EmuCore;
#define CORE_ROM_EXTENSIONS { ".nes" }
#endif

#endif
