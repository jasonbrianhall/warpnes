#include "PPU.hpp"
#include <cstring>

void SNESPPU::reset()
{
    memset(vram, 0, sizeof vram);
    memset(cgram, 0, sizeof cgram);
    memset(oam, 0, sizeof oam);
    memset(regs, 0, sizeof regs);
    inidisp = 0x80; setini = 0; bgmode = 0;
    vramAddr = 0; vmain = 0x80; vramPrefetch = 0;
    cgAddr = 0; cgHigh = false; cgLatch = 0; cgReadHigh = false;
    oamAddr = 0; oamReload = 0; oamLatch = 0;
    m7a = 0; m7b = 0; m7Prev = 0;
    ophct = opvct = 0; counterLatched = ophctHigh = opvctHigh = false;
    ppu1OpenBus = ppu2OpenBus = 0;
}

// VMAIN bits 2-3: address translation for 2/4/8 bpp tile uploads
uint16_t SNESPPU::remapVRAM(uint16_t a) const
{
    switch ((vmain >> 2) & 3) {
    case 1: return (a & 0xFF00) | ((a & 0x001F) << 3) | ((a >> 5) & 7);
    case 2: return (a & 0xFE00) | ((a & 0x003F) << 3) | ((a >> 6) & 7);
    case 3: return (a & 0xFC00) | ((a & 0x007F) << 3) | ((a >> 7) & 7);
    }
    return a;
}

void SNESPPU::vramIncrement(bool high)
{
    if (high != ((vmain & 0x80) != 0)) return;
    static const uint16_t step[4] = { 1, 32, 128, 128 };
    vramAddr += step[vmain & 3];
}

void SNESPPU::write(uint16_t reg, uint8_t v)
{
    reg &= 0x3F;
    regs[reg] = v;
    switch (reg) {
    case 0x00: inidisp = v; break;
    case 0x02: oamReload = (oamReload & 0x200) | (v << 1); oamAddr = oamReload; break;
    case 0x03: oamReload = (oamReload & 0x1FE) | ((v & 1) << 9); oamAddr = oamReload; break;
    case 0x04: // OAMDATA: low table in pairs, high table byte by byte
        if (oamAddr >= 0x200) oam[0x200 | (oamAddr & 0x1F)] = v;
        else if (!(oamAddr & 1)) oamLatch = v;
        else { oam[oamAddr - 1] = oamLatch; oam[oamAddr] = v; }
        oamAddr = (oamAddr + 1) & 0x3FF;
        break;
    case 0x05: bgmode = v; break;
    case 0x15: vmain = v; break;
    case 0x16: vramAddr = (vramAddr & 0xFF00) | v;
               vramPrefetch = vram[(remapVRAM(vramAddr) << 1) & 0xFFFF] | (vram[((remapVRAM(vramAddr) << 1) + 1) & 0xFFFF] << 8); break;
    case 0x17: vramAddr = (vramAddr & 0x00FF) | (v << 8);
               vramPrefetch = vram[(remapVRAM(vramAddr) << 1) & 0xFFFF] | (vram[((remapVRAM(vramAddr) << 1) + 1) & 0xFFFF] << 8); break;
    case 0x18: vram[(remapVRAM(vramAddr) << 1) & 0xFFFF] = v; vramIncrement(false); break;
    case 0x19: vram[((remapVRAM(vramAddr) << 1) + 1) & 0xFFFF] = v; vramIncrement(true); break;
    case 0x1B: m7a = (int16_t)((v << 8) | m7Prev); m7Prev = v; break;
    case 0x1C: m7b = (int8_t)v; m7Prev = v; break;
    case 0x21: cgAddr = v; cgHigh = false; cgReadHigh = false; break;
    case 0x22:
        if (!cgHigh) cgLatch = v;
        else cgram[cgAddr++] = (uint16_t)(((v & 0x7F) << 8) | cgLatch);
        cgHigh = !cgHigh;
        break;
    case 0x33: setini = v; break;
    }
}

uint8_t SNESPPU::read(uint16_t reg, uint8_t openBus)
{
    reg &= 0x3F;
    switch (reg) {
    case 0x34: case 0x35: case 0x36: {   // MPYL/M/H: m7a * (m7b), signed 24-bit
        int32_t r = (int32_t)m7a * m7b;
        return ppu1OpenBus = (uint8_t)(r >> ((reg - 0x34) * 8));
    }
    case 0x37: latchCounters(ophct, opvct); return openBus;   // TODO: latch the real H/V position
    case 0x38: {   // OAMDATAREAD
        uint8_t v = oamAddr >= 0x200 ? oam[0x200 | (oamAddr & 0x1F)] : oam[oamAddr];
        oamAddr = (oamAddr + 1) & 0x3FF;
        return ppu1OpenBus = v;
    }
    case 0x39: {   // VMDATALREAD
        uint8_t v = vramPrefetch & 0xFF;
        if (!(vmain & 0x80)) {
            uint16_t a = remapVRAM(vramAddr) << 1;
            vramPrefetch = vram[a & 0xFFFF] | (vram[(a + 1) & 0xFFFF] << 8);
            vramIncrement(false);
        }
        return ppu1OpenBus = v;
    }
    case 0x3A: {
        uint8_t v = vramPrefetch >> 8;
        if (vmain & 0x80) {
            uint16_t a = remapVRAM(vramAddr) << 1;
            vramPrefetch = vram[a & 0xFFFF] | (vram[(a + 1) & 0xFFFF] << 8);
            vramIncrement(true);
        }
        return ppu1OpenBus = v;
    }
    case 0x3B: {   // CGDATAREAD
        uint8_t v = cgReadHigh ? (uint8_t)((cgram[cgAddr] >> 8) | (ppu2OpenBus & 0x80)) : (uint8_t)cgram[cgAddr];
        if (cgReadHigh) cgAddr++;
        cgReadHigh = !cgReadHigh;
        return ppu2OpenBus = v;
    }
    case 0x3C: { uint8_t v = ophctHigh ? (ophct >> 8) & 1 : ophct & 0xFF; ophctHigh = !ophctHigh; return ppu2OpenBus = v; }
    case 0x3D: { uint8_t v = opvctHigh ? (opvct >> 8) & 1 : opvct & 0xFF; opvctHigh = !opvctHigh; return ppu2OpenBus = v; }
    case 0x3E: return ppu1OpenBus = (ppu1OpenBus & 0x10) | 0x01;          // STAT77: PPU1 version 1
    case 0x3F: {                                                             // STAT78: PPU2 version 3, NTSC
        uint8_t v = (counterLatched ? 0x40 : 0) | (ppu2OpenBus & 0x20) | 0x03;
        counterLatched = false; ophctHigh = opvctHigh = false;
        return ppu2OpenBus = v;
    }
    }
    return openBus;   // write-only registers
}

static inline uint16_t toRGB565(uint16_t c, int bright)
{
    int r = (c & 31) * (bright + 1) / 16;
    int g = ((c >> 5) & 31) * (bright + 1) / 16;
    int b = ((c >> 10) & 31) * (bright + 1) / 16;
    return (uint16_t)((r << 11) | (((g << 1) | (g >> 4)) << 5) | b);
}

void SNESPPU::renderLine(int line, uint16_t* row)
{
    (void)line;
    if (forcedBlank()) { memset(row, 0, WIDTH * 2); return; }
    // TODO: backgrounds (by BGMODE), sprites, windows, colour math, mode 7,
    // 512-wide modes (5, 6, pseudo hi-res; averaged to 256 at first)
    uint16_t c = toRGB565(cgram[0], inidisp & 0x0F);
    for (int x = 0; x < WIDTH; x++) row[x] = c;
}

void SNESPPU::serialize(StateIO& s)
{
    s.bytes(vram, sizeof vram);
    s.bytes(cgram, sizeof cgram);
    s.bytes(oam, sizeof oam);
    s.bytes(regs, sizeof regs);
    s.pod(inidisp); s.pod(setini); s.pod(bgmode);
    s.pod(vramAddr); s.pod(vmain); s.pod(vramPrefetch);
    s.pod(cgAddr); s.pod(cgHigh); s.pod(cgLatch); s.pod(cgReadHigh);
    s.pod(oamAddr); s.pod(oamReload); s.pod(oamLatch);
    s.pod(m7a); s.pod(m7b); s.pod(m7Prev);
}
