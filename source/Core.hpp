#ifndef CORE_HPP
#define CORE_HPP

/*
 * Which emulator core the front end (SDLMainWindow, Rewind) runs: the NES
 * core by default, the SNES core when WARPSNES is defined (make linux-snes,
 * win-snes, or msdos/ make snes). Both have the same outside: loadROM,
 * update, render16, audioCallback, the controllers and save states.
 * The NES core hands the audio callback 8-bit mono; the SNES core
 * (CORE_AUDIO_S16) 16-bit stereo, or 8-bit mono where that won't open.
 */

#ifdef WARPSNES
#include "SNES/WarpSNES.hpp"
#include "SNES/Cheats.hpp"
typedef WarpSNES EmuCore;
#define CORE_AUDIO_S16 1   // makes 16-bit stereo (setAudioFormat says what opened)
#define CORE_ROM_EXTENSIONS { ".sfc", ".smc", ".swc", ".fig" }
#else
#include "Emulation/WarpNES.hpp"
#include "Emulation/GameGenie.hpp"
typedef WarpNES EmuCore;
#define CORE_ROM_EXTENSIONS { ".nes" }
#endif

#endif
