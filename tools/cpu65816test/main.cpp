// Runs the SingleStepTests 65816 suite (github.com/SingleStepTests/65816)
// against WarpSNES's CPU65816. Build with the Makefile here, then:
//   ./cpu65816test path/to/v1/*.json        (add -v for failure details)
// Each file is one opcode in one mode (e or n). A test passes when the
// registers and memory match; the bus check also needs every cycle to match
// (address and direction of each read/write, and where the idle cycles fall).

#include "../../source/SNES/CPU65816.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// A minimal JSON reader for the test files
struct J {
    enum T { NUL, NUM, STR, ARR, OBJ } t = NUL;
    double n = 0; std::string s;
    std::vector<J> a; std::vector<std::pair<std::string, J>> o;
    const J& operator[](const char* k) const {
        for (auto& p : o) if (p.first == k) return p.second;
        static J nul; return nul;
    }
    long i() const { return (long)n; }
};

struct Parser {
    const char* p;
    void ws() { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; }
    J val() {
        ws(); J v;
        if (*p == '{') {
            v.t = J::OBJ; p++; ws();
            if (*p == '}') { p++; return v; }
            for (;;) { ws(); std::string k = str(); ws(); p++; J x = val(); v.o.emplace_back(k, std::move(x)); ws(); if (*p == ',') { p++; continue; } p++; break; }
        } else if (*p == '[') {
            v.t = J::ARR; p++; ws();
            if (*p == ']') { p++; return v; }
            for (;;) { v.a.push_back(val()); ws(); if (*p == ',') { p++; continue; } p++; break; }
        } else if (*p == '"') { v.t = J::STR; v.s = str(); }
        else if (*p == 'n') { p += 4; }
        else { v.t = J::NUM; char* e; v.n = strtod(p, &e); p = e; }
        return v;
    }
    std::string str() { p++; const char* b = p; while (*p != '"') p++; std::string s(b, p); p++; return s; }
};

static void load(CPU65816::Regs& r, const J& s)
{
    r.PC = s["pc"].i(); r.S = s["s"].i(); r.P = s["p"].i(); r.A = s["a"].i();
    r.X = s["x"].i(); r.Y = s["y"].i(); r.DB = s["dbr"].i(); r.D = s["d"].i();
    r.PB = s["pbr"].i(); r.E = s["e"].i() != 0;
}

// The suite's initial states in emulation mode can have S outside page 1,
// which the chip never allows; its expected results have S in page 1
static void fixInitial(CPU65816::Regs& r)
{
    if (r.E) r.S = 0x0100 | (r.S & 0xFF);
}

int main(int argc, char** argv)
{
    bool verbose = false;
    long totalTests = 0, totalState = 0, totalBus = 0;
    SNESBus bus;
    std::vector<std::string> failedFiles;
    for (int f = 1; f < argc; f++) {
        if (!strcmp(argv[f], "-v")) { verbose = true; continue; }
        FILE* fp = fopen(argv[f], "rb");
        if (!fp) { printf("can't open %s\n", argv[f]); continue; }
        fseek(fp, 0, SEEK_END); long len = ftell(fp); fseek(fp, 0, SEEK_SET);
        std::string text(len, 0);
        if (fread(&text[0], 1, len, fp) != (size_t)len) { fclose(fp); continue; }
        fclose(fp);
        Parser ps{text.c_str()};
        J tests = ps.val();
        long n = 0, okState = 0, okBus = 0; int shown = 0;
        for (const J& t : tests.a) {
            n++;
            const J& in = t["initial"]; const J& out = t["final"]; const J& cyc = t["cycles"];
            for (const J& m : in["ram"].a) bus.mem[m.a[0].i()] = m.a[1].i();
            bus.trace.clear();
            CPU65816 cpu(bus);
            load(cpu.regsMutable(), in);
            fixInitial(cpu.regsMutable());
            uint16_t pc0 = cpu.regs().PC;
            uint8_t op = bus.mem[((uint32_t)cpu.regs().PB << 16) | pc0];
            cpu.step();
            if (op == 0x44 || op == 0x54)
                while (cpu.regs().PC == pc0 && bus.trace.size() < cyc.a.size()) cpu.step();

            CPU65816::Regs want; load(want, out);
            const CPU65816::Regs& got = cpu.regs();
            bool stateOk = want.PC == got.PC && want.S == got.S && want.P == got.P && want.A == got.A &&
                           want.X == got.X && want.Y == got.Y && want.DB == got.DB && want.D == got.D &&
                           want.PB == got.PB && want.E == got.E;
            std::string memDiff;
            for (const J& m : out["ram"].a)
                if (bus.mem[m.a[0].i()] != m.a[1].i()) {
                    stateOk = false;
                    char b[64]; snprintf(b, sizeof b, " [%06lX]=%02X want %02lX", m.a[0].i(), bus.mem[m.a[0].i()], m.a[1].i());
                    memDiff += b;
                }
            bool busOk = bus.trace.size() == cyc.a.size();
            for (size_t c = 0; busOk && c < cyc.a.size(); c++) {
                const J& e = cyc.a[c];
                const std::string& fl = e.a[2].s;
                bool valid = fl[0] == 'd' || fl[1] == 'p' || fl[2] == 'v';
                const SNESBus::Cycle& g = bus.trace[c];
                if (!valid) { if (g.kind != 'i') busOk = false; continue; }
                char kind = fl[3] == 'w' ? 'w' : 'r';
                if (g.kind != kind || g.addr != e.a[0].i()) busOk = false;
                else if (kind == 'w' && g.value != e.a[1].i()) busOk = false;
            }
            if (stateOk) okState++;
            if (stateOk && busOk) okBus++;
            if (verbose && (!stateOk || !busOk) && shown < 3) {
                shown++;
                printf("FAIL %s%s%s\n", t["name"].s.c_str(), stateOk ? "" : " state", busOk ? "" : " bus");
                printf("  got  pc=%04X s=%04X p=%02X a=%04X x=%04X y=%04X db=%02X d=%04X pb=%02X e=%d%s\n",
                       got.PC, got.S, got.P, got.A, got.X, got.Y, got.DB, got.D, got.PB, got.E, memDiff.c_str());
                printf("  want pc=%04X s=%04X p=%02X a=%04X x=%04X y=%04X db=%02X d=%04X pb=%02X e=%d\n",
                       want.PC, want.S, want.P, want.A, want.X, want.Y, want.DB, want.D, want.PB, want.E);
                CPU65816::Regs init; load(init, in);
                printf("  init pc=%04X s=%04X p=%02X a=%04X x=%04X y=%04X db=%02X d=%04X pb=%02X e=%d\n",
                       init.PC, init.S, init.P, init.A, init.X, init.Y, init.DB, init.D, init.PB, init.E);
                printf("  bus got: ");
                for (auto& g : bus.trace) if (g.kind == 'i') printf(" io"); else printf(" %c%06X:%02X", g.kind, g.addr, g.value & 0xFF);
                printf("\n  bus want:");
                for (const J& e : cyc.a) {
                    const std::string& fl = e.a[2].s;
                    if (!(fl[0] == 'd' || fl[1] == 'p' || fl[2] == 'v')) printf(" io");
                    else printf(" %c%06lX:%02lX", fl[3] == 'w' ? 'w' : 'r', e.a[0].i(), e.a[1].t == J::NUM ? e.a[1].i() : 0);
                }
                printf("\n");
            }
            for (const J& m : in["ram"].a) bus.mem[m.a[0].i()] = 0;
            for (const J& m : out["ram"].a) bus.mem[m.a[0].i()] = 0;
            for (auto& g : bus.trace) if (g.addr >= 0) bus.mem[g.addr] = 0;
        }
        const char* name = strrchr(argv[f], '/'); name = name ? name + 1 : argv[f];
        if (okState != n || okBus != n) {
            printf("%-12s state %5ld/%ld  bus %5ld/%ld\n", name, okState, n, okBus, n);
            failedFiles.push_back(name);
        }
        totalTests += n; totalState += okState; totalBus += okBus;
    }
    printf("\n%ld tests: state %ld (%.3f%%), state+bus %ld (%.3f%%); %zu files with failures\n",
           totalTests, totalState, totalTests ? 100.0 * totalState / totalTests : 0.0,
           totalBus, totalTests ? 100.0 * totalBus / totalTests : 0.0, failedFiles.size());
    return totalState == totalTests ? 0 : 1;
}
