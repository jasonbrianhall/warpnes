#include "WarpSNES.hpp"
#include <cstdio>
#include <cstring>
#include <utility>
#include <fstream>
#include <iostream>
#include <sstream>
#include "StateIO.hpp"
#include "../UserData.hpp"
#include "SnesStats.hpp"

// NTSC: 262 lines of 1364 master clocks (21.477 MHz), ~60.1 frames a second
static const int CLOCKS_PER_LINE = 1364;
static const int LINES_NTSC = 262;
static const int LINES_PAL = 312;

WarpSNES::WarpSNES()
    : bus(cart, ppu, apu, pad1, pad2), cpu(bus), frame(SCREEN_W * SCREEN_H, 0)
{
}

WarpSNES::~WarpSNES()
{
    unloadROM();
}

bool WarpSNES::loadROM(const std::string& filename)
{
    unloadROM();
    // (the NEC chips' programs can be in the settings folder too)
    std::vector<std::string>& fw = SNESCartridge::firmwareDirs();
    if (!userDataDir().empty() && (fw.empty() || fw.back() != userDataDir())) fw.push_back(userDataDir());
    if (!cart.load(filename)) return false;
    size_t slash = filename.find_last_of("/\\");
    size_t start = slash == std::string::npos ? 0 : slash + 1;
    size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos || dot < start) dot = filename.size();
    romBaseName = filename.substr(start, dot - start);
    loadSRAM();
    reset();
    return true;
}

void WarpSNES::unloadROM()
{
    if (cart.loaded()) saveSRAM();
    cart.unload();
    romBaseName.clear();
}

void WarpSNES::reset()
{
    ppu.reset();
    apu.reset(cart.pal());
    cart.resetChip();
    bus.reset();
    cpu.reset();
    frames = 0;
    std::fill(frame.begin(), frame.end(), 0);
}

void WarpSNES::update()
{
    if (!cart.loaded()) return;
    SnesStats::Scope stats(SnesStats::CPU);   // (the game's code, unless a part says otherwise)
    runFrame();
    SnesStats::frameDone();
}

SNES_STATS_NOINLINE void WarpSNES::runFrame()
{
    int lines = cart.pal() ? LINES_PAL : LINES_NTSC;
    int visible = ppu.overscan() ? SNESPPU::LINES_OVERSCAN : SNESPPU::LINES;
    int top = (SCREEN_H - visible) / 2;   // 8 with 224 lines, 0 with 239

    // Within each line (master clocks from its start): the H/V timer IRQ
    // where HTIME/VTIME put it, DRAM refresh at 536 (the CPU stops for 40),
    // and at 1104 (H = 276) the line is drawn and HDMA runs for the next.
    // Line 0 ends vblank and sets HDMA up; lines 1..visible are drawn;
    // vblank (NMI, joypad auto-read) starts on the line after.
    enum { EV_IRQ, EV_REFRESH, EV_LINE };
    uint64_t lineStart = bus.clock;
    for (int line = 0; line < lines; line++) {
        bus.beginLine(line, lineStart);
        ppu.beginLine(line, line >= 1 && line <= visible && top + line - 1 < SCREEN_H ? &frame[(top + line - 1) * SCREEN_W] : nullptr);
        if (line == 0) { bus.endVBlank(); ppu.frameStart(); }
        if (line == visible + 1) { bus.startVBlank(); ppu.startVBlank(); }
        if (line == visible) bus.vblankDueAt(lineStart + CLOCKS_PER_LINE);
        if (line == visible + 4) bus.endAutoRead();

        struct { int t, kind; } ev[3];
        int n = 0;
        int irqT = bus.irqTime(line);
        if (irqT >= 0) ev[n++] = { irqT, EV_IRQ };
        ev[n++] = { 536, EV_REFRESH };
        ev[n++] = { 1104, EV_LINE };
        for (int i = 1; i < n; i++)   // insertion sort, at most 3
            for (int j = i; j > 0 && ev[j].t < ev[j - 1].t; j--) std::swap(ev[j], ev[j - 1]);

        if (line == 0) {
            while (bus.clock < lineStart + 12) cpu.step();
            bus.syncChip();
            bus.hdmaInit();
        }
        for (int i = 0; i < n; i++) {
            uint64_t t = lineStart + ev[i].t;
            while (bus.clock < t) cpu.step();
            bus.syncChip();               // (the Super FX: its IRQ)
            switch (ev[i].kind) {
            case EV_IRQ: bus.raiseTimerIRQ(); break;
            case EV_REFRESH: bus.idleClocks(40); break;
            case EV_LINE:
                if (line >= 1 && line <= visible && top + line - 1 < SCREEN_H)
                    ppu.renderLine(line, &frame[(top + line - 1) * SCREEN_W]);
                if (line <= visible) bus.hdmaRun();
                break;
            }
        }
        lineStart += CLOCKS_PER_LINE;
        while (bus.clock < lineStart) cpu.step();
        bus.syncChip();
    }
    apu.endFrame(bus.clock);
    frames++;
}

void WarpSNES::render16(uint16_t* buffer)
{
    memcpy(buffer, frame.data(), frame.size() * sizeof(uint16_t));
}

void WarpSNES::audioCallback(uint8_t* stream, int length)
{
    apu.mix(stream, length);
}

// ---------------------------------------------------------------- SRAM

std::string WarpSNES::sramPath() const
{
    return userDataPath(romBaseName + ".srm");   // TODO: 8.3 name on DOS without long names
}

void WarpSNES::loadSRAM()
{
    if (!cart.sramSize()) return;
    std::ifstream f(sramPath(), std::ios::binary);
    if (f) f.read((char*)cart.sramData(), cart.sramSize());
}

void WarpSNES::saveSRAM()
{
    if (!cart.sramSize()) return;
    std::ofstream f(sramPath(), std::ios::binary);
    if (f) f.write((const char*)cart.sramData(), cart.sramSize());
}

// ---------------------------------------------------------------- save states

static const char STATE_MAGIC[4] = { 'W', 'S', 'N', 'S' };
static const uint32_t STATE_VERSION = 4;   // 2: the SPC700 and DSP; 3: the PPU, HDMA; 4: the interlace field

bool WarpSNES::serialize(StateIO& s)
{
    char magic[4];
    uint32_t version = STATE_VERSION;
    memcpy(magic, STATE_MAGIC, 4);
    s.bytes(magic, 4);
    s.pod(version);
    if (s.loading() && (memcmp(magic, STATE_MAGIC, 4) != 0 || version != STATE_VERSION)) return false;
    cpu.serialize(s);
    bus.serialize(s);
    ppu.serialize(s);
    apu.serialize(s);
    pad1.serialize(s);
    pad2.serialize(s);
    cart.serialize(s);
    s.pod(frames);
    return s.ok();
}

bool WarpSNES::saveStateToStream(std::ostream& out)
{
    if (!cart.loaded()) return false;
    StateIO s(out);
    return serialize(s);
}

bool WarpSNES::loadStateFromStream(std::istream& in)
{
    if (!cart.loaded()) return false;
    StateIO s(in);
    return serialize(s);
}

bool WarpSNES::saveStateToBuffer(std::vector<uint8_t>& out)
{
    std::ostringstream o(std::ios::binary);
    if (!saveStateToStream(o)) return false;
    const std::string& d = o.str();
    out.assign(d.begin(), d.end());
    return true;
}

bool WarpSNES::loadStateFromBuffer(const std::vector<uint8_t>& in)
{
    std::istringstream i(std::string(in.begin(), in.end()), std::ios::binary);
    return loadStateFromStream(i);
}

std::string WarpSNES::statePath(const std::string& filename) const
{
    return userDataPath(filename);   // TODO: the 8.3 name WarpNES uses on DOS without long names
}

bool WarpSNES::stateExists(const std::string& filename) const
{
    std::ifstream f(statePath(filename), std::ios::binary);
    return f.is_open();
}

void WarpSNES::saveState(const std::string& filename)
{
    std::ofstream f(statePath(filename), std::ios::binary);
    if (!f || !saveStateToStream(f))
        std::cerr << "Error: could not save state to " << statePath(filename) << std::endl;
}

bool WarpSNES::loadState(const std::string& filename)
{
    std::ifstream f(statePath(filename), std::ios::binary);
    return f && loadStateFromStream(f);
}
