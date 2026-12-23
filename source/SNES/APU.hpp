#ifndef SNES_APU_HPP
#define SNES_APU_HPP

/*
 * The sound side: the SPC700 CPU with its 64 KB of audio RAM, and the
 * S-DSP (8 BRR sample voices, ADSR, echo), talking to the main CPU through
 * four ports ($2140-$2143).
 *
 * Skeleton: no SPC700 yet. The ports fake the boot ROM's "ready" signature
 * ($AA, $BB) and then echo what the CPU writes, which gets most games past
 * their sound upload loops without sound. Output is silence.
 * Next: SPC700 interpreter + IPL ROM, then the DSP at 32 kHz, resampled to
 * the output rate.
 */

#include <cstdint>
#include "StateIO.hpp"

class SNESAPU
{
public:
    void reset();
    uint8_t cpuRead(int port);              // $2140-$2143 (port 0-3)
    void cpuWrite(int port, uint8_t value);

    // Catch up to the main CPU (master clocks since power on)
    void runTo(uint64_t masterClock) { clock = masterClock; }

    // Signed 8-bit mono, as the SDL front end opens the device
    void mix(uint8_t* stream, int length);

    void serialize(StateIO& s);

    uint8_t aram[0x10000];

private:
    uint8_t toSPC[4];      // written by the CPU
    uint8_t fromSPC[4];    // written by the SPC700
    bool booted;           // the CPU has written a port
    uint64_t clock;
};

#endif
