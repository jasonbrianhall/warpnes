#ifndef SNES_PPU_HPP
#define SNES_PPU_HPP

/*
 * The SNES picture processor (S-PPU1/S-PPU2): registers $2100-$213F, video
 * RAM (64 KB), palette (CGRAM, 256 BGR555 colours) and sprite table (OAM).
 *
 * Skeleton: the registers and the VRAM/CGRAM/OAM ports work; drawing only
 * fills each line with the backdrop colour (CGRAM 0) at the screen
 * brightness. Next: BG modes 0-1, sprites, then 2-7, windows, colour math.
 * Lines are drawn whole (renderLine), not dot by dot, so it stays fast
 * enough for MS-DOS.
 */

#include <cstdint>
#include "StateIO.hpp"

class SNESPPU
{
public:
    enum { WIDTH = 256, LINES = 224, LINES_OVERSCAN = 239 };

    void reset();
    uint8_t read(uint16_t reg, uint8_t openBus);   // $21xx
    void write(uint16_t reg, uint8_t value);

    // One visible line (1..224 or 1..239) into the 256-pixel RGB565 row.
    void renderLine(int line, uint16_t* row);
    bool overscan() const { return (setini & 0x04) != 0; }
    bool forcedBlank() const { return (inidisp & 0x80) != 0; }

    // H/V counter latch ($2137, or $4201 bit 7)
    void latchCounters(int h, int v) { ophct = h; opvct = v; counterLatched = true; }

    void serialize(StateIO& s);

    uint8_t vram[0x10000];
    uint16_t cgram[256];
    uint8_t oam[544];

private:
    uint8_t inidisp, setini, bgmode;
    uint8_t regs[0x40];          // everything else written, by register
    uint16_t vramAddr;
    uint8_t vmain;
    uint16_t vramPrefetch;
    uint8_t cgAddr;              // word address
    bool cgHigh;                 // next CGDATA write is the high byte
    uint8_t cgLatch;
    bool cgReadHigh;
    uint16_t oamAddr;            // byte address
    uint16_t oamReload;
    uint8_t oamLatch;
    int16_t m7a;
    int8_t m7b;
    uint8_t m7Prev;
    uint16_t ophct, opvct;
    bool counterLatched, ophctHigh, opvctHigh;
    uint8_t ppu1OpenBus, ppu2OpenBus;

    uint16_t remapVRAM(uint16_t a) const;
    void vramIncrement(bool high);
};

#endif
