#include "CPU65816.hpp"
#include <cstdio>

void CPU65816::reset()
{
    r = Regs{};
    r.E = true;
    r.P = FI | FM | FX;
    r.S = 0x01FF;
    r.D = 0; r.DB = 0; r.PB = 0;
    stp = wai = false;
    r.PC = bus.read(0xFFFC) | (bus.read(0xFFFD) << 8);
}

void CPU65816::widthsChanged()
{
    if (r.E) { r.P |= FM | FX; r.S = 0x0100 | (r.S & 0xFF); }
    if (x8()) { r.X &= 0xFF; r.Y &= 0xFF; }
}

uint8_t CPU65816::fetch() { return bus.read(((uint32_t)r.PB << 16) | r.PC++); }
uint16_t CPU65816::fetch16() { uint8_t lo = fetch(); return lo | (fetch() << 8); }
uint32_t CPU65816::fetch24() { uint16_t lo = fetch16(); return lo | ((uint32_t)fetch() << 16); }

void CPU65816::push8(uint8_t v)
{
    bus.write(r.S, v);
    r.S = r.E ? (uint16_t)(0x0100 | ((r.S - 1) & 0xFF)) : (uint16_t)(r.S - 1);
}

uint8_t CPU65816::pull8()
{
    r.S = r.E ? (uint16_t)(0x0100 | ((r.S + 1) & 0xFF)) : (uint16_t)(r.S + 1);
    return bus.read(r.S);
}

uint16_t CPU65816::readW(uint32_t a, bool w8)
{
    uint8_t lo = bus.read(a);
    return w8 ? lo : (uint16_t)(lo | (bus.read((a + 1) & 0xFFFFFF) << 8));
}

void CPU65816::writeW(uint32_t a, uint16_t v, bool w8)
{
    bus.write(a, v & 0xFF);
    if (!w8) bus.write((a + 1) & 0xFFFFFF, v >> 8);
}

void CPU65816::setNZ(uint16_t v, bool w8)
{
    r.P &= ~(FN | FZ);
    if (w8) { if (!(v & 0xFF)) r.P |= FZ; if (v & 0x80) r.P |= FN; }
    else    { if (!v) r.P |= FZ; if (v & 0x8000) r.P |= FN; }
}

uint32_t CPU65816::aDP()
{
    uint8_t o = fetch();
    if (r.D & 0xFF) bus.idle();
    return (uint16_t)(r.D + o);
}
uint32_t CPU65816::aAbs() { return ((uint32_t)r.DB << 16) | fetch16(); }
uint32_t CPU65816::aAbsX() { return ((((uint32_t)r.DB << 16) | fetch16()) + r.X) & 0xFFFFFF; }
uint32_t CPU65816::aLong() { return fetch24(); }

void CPU65816::interrupt(uint16_t nativeVector, uint16_t emuVector)
{
    bus.idle(); bus.idle();
    if (!r.E) push8(r.PB);
    push16(r.PC);
    push8(r.E ? (r.P & ~0x10) : r.P);   // emulation mode: B clear for hardware interrupts
    r.P = (r.P | FI) & ~FD;
    r.PB = 0;
    uint16_t v = r.E ? emuVector : nativeVector;
    r.PC = bus.read(v) | (bus.read(v + 1) << 8);
}

void CPU65816::branch(bool take)
{
    int8_t rel = (int8_t)fetch();
    if (take) { bus.idle(); r.PC = (uint16_t)(r.PC + rel); }
}

void CPU65816::compare(uint16_t reg, uint16_t v, bool w8)
{
    if (w8) { reg &= 0xFF; v &= 0xFF; }
    r.P = (reg >= v) ? (r.P | FC) : (r.P & ~FC);
    setNZ((uint16_t)(reg - v), w8);
}

void CPU65816::step()
{
    if (stp) { bus.idle(); return; }
    if (bus.nmiPending) { bus.nmiPending = false; wai = false; interrupt(0xFFEA, 0xFFFA); return; }
    if (bus.irqLine) {
        if (!(r.P & FI)) { wai = false; interrupt(0xFFEE, 0xFFFE); return; }
        wai = false;   // WAI with I set: carries on with the next instruction
    }
    if (wai) { bus.idle(); return; }

    uint16_t pc = r.PC;
    uint8_t op = fetch();
    uint32_t a;
    switch (op) {
    // flags
    case 0x18: bus.idle(); r.P &= ~FC; break;                       // CLC
    case 0x38: bus.idle(); r.P |= FC; break;                        // SEC
    case 0x58: bus.idle(); r.P &= ~FI; break;                       // CLI
    case 0x78: bus.idle(); r.P |= FI; break;                        // SEI
    case 0xB8: bus.idle(); r.P &= ~FV; break;                       // CLV
    case 0xD8: bus.idle(); r.P &= ~FD; break;                       // CLD
    case 0xF8: bus.idle(); r.P |= FD; break;                        // SED
    case 0xC2: r.P &= ~fetch(); bus.idle(); widthsChanged(); break; // REP
    case 0xE2: r.P |= fetch(); bus.idle(); widthsChanged(); break;  // SEP
    case 0xFB: {                                                    // XCE
        bus.idle();
        bool c = r.P & FC;
        r.P = r.E ? (r.P | FC) : (r.P & ~FC);
        r.E = c;
        widthsChanged();
        break;
    }
    // loads and stores
    case 0xA9: if (m8()) { r.A = (r.A & 0xFF00) | fetch(); setNZ(r.A, true); } else { r.A = fetch16(); setNZ(r.A, false); } break;
    case 0xA2: r.X = x8() ? fetch() : fetch16(); setNZ(r.X, x8()); break;
    case 0xA0: r.Y = x8() ? fetch() : fetch16(); setNZ(r.Y, x8()); break;
    case 0xA5: a = aDP();  goto lda;
    case 0xAD: a = aAbs(); goto lda;
    case 0xAF: a = aLong(); goto lda;
    case 0xBD: a = aAbsX(); goto lda;
    lda: {
        uint16_t v = readW(a, m8());
        r.A = m8() ? (uint16_t)((r.A & 0xFF00) | v) : v;
        setNZ(v, m8());
        break;
    }
    case 0x85: writeW(aDP(), r.A, m8()); break;                     // STA dp
    case 0x8D: writeW(aAbs(), r.A, m8()); break;                    // STA abs
    case 0x8F: writeW(aLong(), r.A, m8()); break;                   // STA long
    case 0x9D: a = aAbsX(); bus.idle(); writeW(a, r.A, m8()); break;// STA abs,X
    case 0x86: writeW(aDP(), r.X, x8()); break;                     // STX dp
    case 0x8E: writeW(aAbs(), r.X, x8()); break;                    // STX abs
    case 0x84: writeW(aDP(), r.Y, x8()); break;                     // STY dp
    case 0x8C: writeW(aAbs(), r.Y, x8()); break;                    // STY abs
    case 0x64: writeW(aDP(), 0, m8()); break;                       // STZ dp
    case 0x9C: writeW(aAbs(), 0, m8()); break;                      // STZ abs
    case 0x9E: a = aAbsX(); bus.idle(); writeW(a, 0, m8()); break;  // STZ abs,X
    // compares
    case 0xC9: compare(r.A, m8() ? fetch() : fetch16(), m8()); break;
    case 0xE0: compare(r.X, x8() ? fetch() : fetch16(), x8()); break;
    case 0xC0: compare(r.Y, x8() ? fetch() : fetch16(), x8()); break;
    // increments
    case 0x1A: bus.idle(); r.A = m8() ? (uint16_t)((r.A & 0xFF00) | ((r.A + 1) & 0xFF)) : (uint16_t)(r.A + 1); setNZ(r.A, m8()); break;
    case 0x3A: bus.idle(); r.A = m8() ? (uint16_t)((r.A & 0xFF00) | ((r.A - 1) & 0xFF)) : (uint16_t)(r.A - 1); setNZ(r.A, m8()); break;
    case 0xE8: bus.idle(); r.X = x8() ? (r.X + 1) & 0xFF : (uint16_t)(r.X + 1); setNZ(r.X, x8()); break;
    case 0xC8: bus.idle(); r.Y = x8() ? (r.Y + 1) & 0xFF : (uint16_t)(r.Y + 1); setNZ(r.Y, x8()); break;
    case 0xCA: bus.idle(); r.X = x8() ? (r.X - 1) & 0xFF : (uint16_t)(r.X - 1); setNZ(r.X, x8()); break;
    case 0x88: bus.idle(); r.Y = x8() ? (r.Y - 1) & 0xFF : (uint16_t)(r.Y - 1); setNZ(r.Y, x8()); break;
    // transfers
    case 0xAA: bus.idle(); r.X = x8() ? r.A & 0xFF : r.A; setNZ(r.X, x8()); break;                       // TAX
    case 0xA8: bus.idle(); r.Y = x8() ? r.A & 0xFF : r.A; setNZ(r.Y, x8()); break;                       // TAY
    case 0x8A: bus.idle(); r.A = m8() ? (uint16_t)((r.A & 0xFF00) | (r.X & 0xFF)) : r.X; setNZ(r.A, m8()); break; // TXA
    case 0x98: bus.idle(); r.A = m8() ? (uint16_t)((r.A & 0xFF00) | (r.Y & 0xFF)) : r.Y; setNZ(r.A, m8()); break; // TYA
    case 0x1B: bus.idle(); r.S = r.E ? (uint16_t)(0x0100 | (r.A & 0xFF)) : r.A; break;                  // TCS
    case 0x9A: bus.idle(); r.S = r.E ? (uint16_t)(0x0100 | (r.X & 0xFF)) : r.X; break;                  // TXS
    case 0x5B: bus.idle(); r.D = r.A; setNZ(r.D, false); break;                                         // TCD
    case 0x7B: bus.idle(); r.A = r.D; setNZ(r.A, false); break;                                         // TDC
    // stack
    case 0x48: bus.idle(); if (m8()) push8(r.A & 0xFF); else push16(r.A); break;                         // PHA
    case 0x68: bus.idle(); bus.idle(); if (m8()) r.A = (r.A & 0xFF00) | pull8(); else r.A = pull16(); setNZ(r.A, m8()); break; // PLA
    case 0xDA: bus.idle(); if (x8()) push8(r.X & 0xFF); else push16(r.X); break;                         // PHX
    case 0xFA: bus.idle(); bus.idle(); r.X = x8() ? pull8() : pull16(); setNZ(r.X, x8()); break;         // PLX
    case 0x5A: bus.idle(); if (x8()) push8(r.Y & 0xFF); else push16(r.Y); break;                         // PHY
    case 0x7A: bus.idle(); bus.idle(); r.Y = x8() ? pull8() : pull16(); setNZ(r.Y, x8()); break;         // PLY
    case 0x08: bus.idle(); push8(r.P); break;                                                            // PHP
    case 0x28: bus.idle(); bus.idle(); r.P = pull8(); widthsChanged(); break;                            // PLP
    case 0x8B: bus.idle(); push8(r.DB); break;                                                           // PHB
    case 0xAB: bus.idle(); bus.idle(); r.DB = pull8(); setNZ(r.DB, true); break;                         // PLB
    case 0x0B: bus.idle(); push16(r.D); break;                                                           // PHD
    case 0x2B: bus.idle(); bus.idle(); r.D = pull16(); setNZ(r.D, false); break;                         // PLD
    case 0x4B: bus.idle(); push8(r.PB); break;                                                           // PHK
    // jumps and branches
    case 0x4C: r.PC = fetch16(); break;                                                                  // JMP abs
    case 0x5C: a = fetch24(); r.PB = a >> 16; r.PC = a & 0xFFFF; break;                                  // JML long
    case 0x20: { uint16_t t = fetch16(); bus.idle(); push16(r.PC - 1); r.PC = t; break; }                // JSR abs
    case 0x60: bus.idle(); bus.idle(); r.PC = pull16() + 1; bus.idle(); break;                           // RTS
    case 0x22: { uint16_t t = fetch16(); push8(r.PB); bus.idle(); uint8_t b = fetch();                   // JSL
                 push16(r.PC - 1); r.PB = b; r.PC = t; break; }
    case 0x6B: bus.idle(); bus.idle(); r.PC = pull16() + 1; r.PB = pull8(); break;                       // RTL
    case 0x40:                                                                                           // RTI
        bus.idle(); bus.idle(); r.P = pull8(); widthsChanged(); r.PC = pull16();
        if (!r.E) r.PB = pull8();
        break;
    case 0x80: branch(true); break;                                                                      // BRA
    case 0x10: branch(!(r.P & FN)); break;                                                               // BPL
    case 0x30: branch(r.P & FN); break;                                                                  // BMI
    case 0x50: branch(!(r.P & FV)); break;                                                               // BVC
    case 0x70: branch(r.P & FV); break;                                                                  // BVS
    case 0x90: branch(!(r.P & FC)); break;                                                               // BCC
    case 0xB0: branch(r.P & FC); break;                                                                  // BCS
    case 0xD0: branch(!(r.P & FZ)); break;                                                               // BNE
    case 0xF0: branch(r.P & FZ); break;                                                                  // BEQ
    // misc
    case 0xEA: bus.idle(); break;                                                                        // NOP
    case 0xCB: bus.idle(); bus.idle(); wai = true; break;                                                // WAI
    case 0xDB: bus.idle(); bus.idle(); stp = true; break;                                                // STP
    default:
        if (!reported[op]) {
            reported[op] = true;
            unimplementedCount++;
            printf("65816: opcode $%02X at $%02X:%04X not implemented yet\n", op, r.PB, pc);
        }
        bus.idle();
        break;
    }
}
