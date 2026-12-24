#ifndef SPC700_TESTBUS_HPP
#define SPC700_TESTBUS_HPP

// Stand-in for SPCBus when the SPC700 is built for the test runner: a flat
// 64 KB of RAM (no I/O registers, no IPL ROM) and a log of every bus cycle,
// to compare with the test's cycles.

#include <cstdint>
#include <vector>

class SPCBus
{
public:
    struct Cycle { int32_t addr; int16_t value; char kind; };   // kind: r, w, i(dle)
    uint8_t mem[0x10000] = {};
    std::vector<Cycle> trace;

    uint8_t read(uint16_t a) { uint8_t v = mem[a]; trace.push_back({a, v, 'r'}); return v; }
    void write(uint16_t a, uint8_t v) { mem[a] = v; trace.push_back({a, v, 'w'}); }
    void idle() { trace.push_back({-1, -1, 'i'}); }
};

#endif
