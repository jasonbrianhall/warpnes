#ifndef CPU65816_TESTBUS_HPP
#define CPU65816_TESTBUS_HPP

// Stand-in for SNESBus when the CPU is built for the test runner: flat 16 MB
// of RAM and a log of every bus cycle, to compare with the test's cycles.

#include <cstdint>
#include <vector>

class SNESBus
{
public:
    struct Cycle { int32_t addr; int16_t value; char kind; };   // kind: r, w, i(dle)
    std::vector<uint8_t> mem = std::vector<uint8_t>(1 << 24);
    std::vector<Cycle> trace;
    bool nmiPending = false, irqLine = false;
    bool cpuFetch = false;           // (set by the CPU around opcode and operand fetches)

    uint8_t read(uint32_t a) { uint8_t v = mem[a]; trace.push_back({(int32_t)a, v, 'r'}); return v; }
    void write(uint32_t a, uint8_t v) { mem[a] = v; trace.push_back({(int32_t)a, v, 'w'}); }
    void idle() { trace.push_back({-1, -1, 'i'}); }
};

#endif
