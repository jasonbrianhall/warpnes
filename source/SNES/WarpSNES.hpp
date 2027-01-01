#ifndef WARP_SNES_HPP
#define WARP_SNES_HPP

/*
 * WarpSNES: the SNES core, with the same outside as WarpNES (load a ROM,
 * update() one frame, render16() the picture, audioCallback(), the two
 * controllers, save states), so the SDL front end, the rewind history and
 * the MS-DOS video code use it unchanged. Core.hpp picks which core a
 * build gets (WARPSNES defined: this one).
 *
 * The picture is 256x240 like the NES's: the SNES's 224 lines are centred
 * (8 blank lines above and below), 239 with overscan on.
 */

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>
#include "Cartridge.hpp"
#include "PPU.hpp"
#include "APU.hpp"
#include "Pad.hpp"
#include "Bus.hpp"
#include "CPU65816.hpp"

class WarpSNES
{
public:
    enum { SCREEN_W = 256, SCREEN_H = 240 };

    WarpSNES();
    ~WarpSNES();

    bool loadROM(const std::string& filename);
    void unloadROM();
    bool isROMLoaded() const { return cart.loaded(); }
    const std::string& getROMBaseName() const { return romBaseName; }

    void reset();
    void update();                       // one frame
    void render16(uint16_t* buffer);     // SCREEN_W x SCREEN_H, RGB565
    // Frame skipping: the frames run while it's on aren't drawn (the picture
    // stays the last one drawn); the game, the sound and the timing run the
    // same, and the PPU still works out what the game can read of drawing
    void setSkipDraw(bool on) { ppu.setSkipDraw(on); }
    bool skippingDraw() const { return ppu.skippingDraw(); }

    void audioCallback(uint8_t* stream, int length);
    // What the front end opened: rate, and 16-bit stereo or 8-bit mono
    void setAudioFormat(int rate, bool s16Stereo) { apu.setOutput(rate, s16Stereo); }

    SNESPad& getController1() { return pad1; }
    SNESPad& getController2() { return pad2; }
    // The Super Multitap in port 2, for 4-player games: players 3 and 4
    // (pad 2 goes through its first port; see SNESBus)
    void setMultitap(bool on) { bus.setMultitap(on); }
    bool isMultitap() const { return bus.multitapOn(); }
    SNESPad& getController3() { return bus.multitapPad(0); }
    SNESPad& getController4() { return bus.multitapPad(1); }
    // Auto: the game is one known to take four players (its file name or
    // header title)
    bool romWantsMultitap(const std::string& path) const
    {
        return snesMultitapGame(path.substr(path.find_last_of("/\\") + 1)) || snesMultitapGame(cart.title());
    }

    // Save states (same file names and places as WarpNES)
    void saveState(const std::string& filename);
    bool loadState(const std::string& filename);
    bool stateExists(const std::string& filename) const;
    std::string statePath(const std::string& filename) const;
    bool saveStateToStream(std::ostream& out);
    bool loadStateFromStream(std::istream& in);
    bool saveStateToBuffer(std::vector<uint8_t>& out);
    bool loadStateFromBuffer(const std::vector<uint8_t>& in);

    // Light gun: the Super Scope comes later; for now there is none
    void enableZapper(bool) {}
    bool isZapperEnabled() const { return false; }
    void setZapperState(int, int, bool) {}

    const CPU65816& cpuCore() const { return cpu; }
    uint64_t frameCount() const { return frames; }

private:
    SNESCartridge cart;
    SNESPPU ppu;
    SNESAPU apu;
    SNESPad pad1, pad2;
    SNESBus bus;
    CPU65816 cpu;

    std::string romBaseName;
    std::vector<uint16_t> frame;         // SCREEN_W x SCREEN_H
    uint64_t frames = 0;

    void runFrame();                     // update(): the frame itself
    std::string sramPath() const;
    void loadSRAM();
    void saveSRAM();
    bool serialize(class StateIO& s);
};

#endif
