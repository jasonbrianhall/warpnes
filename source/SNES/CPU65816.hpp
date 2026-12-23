#ifndef SNES_CPU65816_HPP
#define SNES_CPU65816_HPP

/*
 * The 65C816 (in the SNES's 5A22): 16-bit A/X/Y with the M and X width
 * flags, 24-bit addresses (program and data banks), direct page, and the
 * 6502 emulation mode it starts in.
 *
 * An interpreter: step() runs one instruction. It touches memory only
 * through SNESBus::read/write/idle, so a later static recompiler
 * (snes2cpp, like nes2cpp) can replace step() for translated code and keep
 * the registers, interrupts and bus as they are.
 *
 * Skeleton: registers, reset, NMI/IRQ, WAI/STP, and the instructions a
 * game's reset code uses first. Anything else is reported once and
 * skipped; the full set is the next step.
 */

#include <cstdint>
#include "Bus.hpp"
#include "StateIO.hpp"

class CPU65816
{
public:
    struct Regs {
        uint16_t A, X, Y, S, D, PC;
        uint8_t DB, PB, P;
        bool E;
    };
    enum : uint8_t { FC = 0x01, FZ = 0x02, FI = 0x04, FD = 0x08, FX = 0x10, FM = 0x20, FV = 0x40, FN = 0x80 };

    explicit CPU65816(SNESBus& b) : bus(b) {}

    void reset();
    void step();                 // one instruction (or interrupt entry, or a wait cycle)

    const Regs& regs() const { return r; }
    bool stopped() const { return stp; }
    // Opcodes reached that aren't implemented yet (0 once the set is complete)
    int unimplementedSeen() const { return unimplementedCount; }

    void serialize(StateIO& s) { s.pod(r); s.pod(stp); s.pod(wai); }

private:
    SNESBus& bus;
    Regs r{};
    bool stp = false, wai = false;
    bool reported[256] = {};
    int unimplementedCount = 0;

    bool m8() const { return r.E || (r.P & FM); }
    bool x8() const { return r.E || (r.P & FX); }
    void widthsChanged();

    uint8_t fetch();
    uint16_t fetch16();
    uint32_t fetch24();
    void push8(uint8_t v);
    uint8_t pull8();
    void push16(uint16_t v) { push8(v >> 8); push8(v & 0xFF); }
    uint16_t pull16() { uint8_t lo = pull8(); return lo | (pull8() << 8); }
    uint16_t readW(uint32_t a, bool w8);
    void writeW(uint32_t a, uint16_t v, bool w8);
    void setNZ(uint16_t v, bool w8);

    uint32_t aDP();
    uint32_t aAbs();
    uint32_t aAbsX();
    uint32_t aLong();

    void interrupt(uint16_t nativeVector, uint16_t emuVector);
    void branch(bool take);
    void compare(uint16_t reg, uint16_t v, bool w8);
};

#endif
