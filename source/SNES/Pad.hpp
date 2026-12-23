#ifndef SNES_PAD_HPP
#define SNES_PAD_HPP

/*
 * A standard SNES controller: 12 buttons, read 16 bits at a time (by the
 * auto-read at vblank into $4218-$421F, or bit by bit from $4016/$4017).
 *
 * The front end still sets the NES-style buttons (A, B, Select, Start, the
 * D-pad) through setButtonState(Player, ControllerButton, bool), so the
 * existing input code drives it unchanged; X, Y, L and R are set with
 * setSNESButton until the Input menu has them.
 */

#include <cstdint>
#include "../Emulation/ControllerSDL.hpp"   // ControllerButton, Player
#include "StateIO.hpp"

enum SNESButton
{
    SNES_B = 0, SNES_Y, SNES_SELECT, SNES_START,
    SNES_UP, SNES_DOWN, SNES_LEFT, SNES_RIGHT,
    SNES_A, SNES_X, SNES_L, SNES_R,
    SNES_BUTTONS
};

class SNESPad
{
public:
    void setButtonState(Player, ControllerButton b, bool down)
    {
        static const SNESButton fromNES[8] = { SNES_A, SNES_B, SNES_SELECT, SNES_START,
                                               SNES_UP, SNES_DOWN, SNES_LEFT, SNES_RIGHT };
        if ((int)b >= 0 && (int)b < 8) setSNESButton(fromNES[b], down);
    }
    void setSNESButton(SNESButton b, bool down)
    {
        uint16_t bit = 0x8000 >> b;
        held = down ? (held | bit) : (held & ~bit);
    }
    // The 16 bits as the auto-read stores them: B Y Sel St U D L R A X L R 0 0 0 0
    uint16_t bits() const { return held; }

    // Serial port ($4016 strobe, $4016/$4017 data bit 0)
    void strobe(bool on) { latching = on; if (on) shift = held; }
    uint8_t serialBit()
    {
        if (latching) shift = held;
        uint8_t b = (shift & 0x8000) ? 1 : 0;
        shift = (uint16_t)((shift << 1) | 1);
        return b;
    }

    void serialize(StateIO& s) { s.pod(held); s.pod(shift); s.pod(latching); }

private:
    uint16_t held = 0, shift = 0;
    bool latching = false;
};

#endif
