#ifndef SNES_BUS_HPP
#define SNES_BUS_HPP

/*
 * The 24-bit address bus seen by the 65C816: work RAM, the PPU and APU
 * ports, the CPU's own I/O ($4200-$421F: interrupts, multiply/divide,
 * joypad auto-read), DMA ($43xx) and the cartridge.
 *
 * Every access adds its memory speed (6, 8 or 12 master clocks) to clock,
 * which is what the frame loop runs the CPU against. The CPU calls only
 * read(), write() and idle(): a recompiled game (the snes2cpp idea) would
 * call the same three, so nothing here depends on the CPU being an
 * interpreter.
 */

#include <cstdint>
#include "Cartridge.hpp"
#include "PPU.hpp"
#include "APU.hpp"
#include "Pad.hpp"
#include "StateIO.hpp"

class SNESBus
{
public:
    SNESBus(SNESCartridge& c, SNESPPU& p, SNESAPU& a, SNESPad& p1, SNESPad& p2)
        : cart(c), ppu(p), apu(a), pad1(p1), pad2(p2) {}

    void reset();

    uint8_t read(uint32_t addr);
    void write(uint32_t addr, uint8_t value);
    void idle() { clock += 6; }          // an internal CPU cycle

    uint64_t clock = 0;                  // master clocks since power on

    // Set by the frame loop; the CPU takes them between instructions
    bool nmiPending = false;
    bool irqLine = false;

    // Frame loop events
    void startVBlank(int line);
    void endVBlank();
    void lineStart(int line);
    bool inVBlank() const { return vblank; }

    void serialize(StateIO& s);

    uint8_t wram[0x20000];

private:
    SNESCartridge& cart;
    SNESPPU& ppu;
    SNESAPU& apu;
    SNESPad& pad1;
    SNESPad& pad2;

    uint8_t mdr = 0;                     // open bus: the last value on the data bus
    uint32_t wramAddr = 0;               // $2181-$2183

    // $4200-$421F
    uint8_t nmitimen = 0, wrio = 0xFF, wrmpya = 0xFF, htimeL = 0xFF, htimeH = 1, vtimeL = 0xFF, vtimeH = 1;
    uint16_t wrdiv = 0xFFFF;
    uint16_t rddiv = 0, rdmpy = 0;
    uint8_t memsel = 0, hdmaen = 0;
    bool nmiFlag = false, timeUp = false, vblank = false, autoReadBusy = false;
    uint16_t joy[4] = {};

    struct DMAChannel {
        uint8_t ctrl = 0xFF, bAddr = 0xFF;
        uint16_t aAddr = 0xFFFF;
        uint8_t aBank = 0xFF;
        uint16_t count = 0xFFFF;         // also the HDMA indirect address
        uint8_t indirectBank = 0xFF;
        uint16_t hdmaAddr = 0xFFFF;      // A2A
        uint8_t lineCounter = 0xFF;
        uint8_t unused = 0xFF;
    } dma[8];

    int speed(uint32_t addr) const;
    uint8_t readIO(uint16_t a);
    void writeIO(uint16_t a, uint8_t v);
    uint8_t readB(uint8_t reg);          // B bus: $21xx
    void writeB(uint8_t reg, uint8_t v);
    void runDMA(uint8_t channels);
};

#endif
