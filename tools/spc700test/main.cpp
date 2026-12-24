// Runs the SingleStepTests spc700 suite (github.com/SingleStepTests/spc700)
// against WarpSNES's SPC700. Build with the Makefile here, then:
//   ./spc700test path/to/v1/*.json        (add -v for failure details)
// Each file is one opcode. A test passes when the registers and memory
// match; the bus check also needs every cycle to match (address, value and
// direction of each read/write, and where the idle cycles fall). The suite
// gives no value for a read of memory it didn't set, so only the address
// of such a read is checked.

#include "../../source/SNES/SPC700.hpp"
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

static void load(SPC700::Regs& r, const J& s)
{
    r.PC = s["pc"].i(); r.A = s["a"].i(); r.X = s["x"].i(); r.Y = s["y"].i();
    r.S = s["sp"].i(); r.P = s["psw"].i();
}

int main(int argc, char** argv)
{
    bool verbose = false;
    long totalTests = 0, totalState = 0, totalBus = 0;
    static SPCBus bus;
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
            memset(bus.mem, 0, sizeof bus.mem);
            for (const J& m : in["ram"].a) bus.mem[m.a[0].i()] = m.a[1].i();
            bus.trace.clear();
            SPC700 cpu(bus);
            load(cpu.regsMutable(), in);
            cpu.step();
            // SLEEP and STOP: the suite runs the halted chip on to its cycle count
            while (cpu.stopped() && bus.trace.size() < cyc.a.size()) cpu.step();

            SPC700::Regs want; load(want, out);
            const SPC700::Regs& got = cpu.regs();
            bool stateOk = want.PC == got.PC && want.S == got.S && want.P == got.P &&
                           want.A == got.A && want.X == got.X && want.Y == got.Y;
            std::string memDiff;
            for (const J& m : out["ram"].a)
                if (bus.mem[m.a[0].i()] != m.a[1].i()) {
                    stateOk = false;
                    char b[64]; snprintf(b, sizeof b, " [%04lX]=%02X want %02lX", m.a[0].i(), bus.mem[m.a[0].i()], m.a[1].i());
                    memDiff += b;
                }
            bool busOk = bus.trace.size() == cyc.a.size();
            for (size_t c = 0; busOk && c < cyc.a.size(); c++) {
                const J& e = cyc.a[c];
                const std::string& kindS = e.a[2].s;
                const SPCBus::Cycle& g = bus.trace[c];
                if (kindS == "wait") { if (g.kind != 'i') busOk = false; continue; }
                char kind = kindS == "write" ? 'w' : 'r';
                if (g.kind != kind || g.addr != e.a[0].i()) busOk = false;
                else if (e.a[1].t == J::NUM && g.value != e.a[1].i()) busOk = false;
            }
            if (stateOk) okState++;
            if (stateOk && busOk) okBus++;
            if (verbose && (!stateOk || !busOk) && shown < 3) {
                shown++;
                printf("FAIL %s%s%s\n", t["name"].s.c_str(), stateOk ? "" : " state", busOk ? "" : " bus");
                printf("  got  pc=%04X a=%02X x=%02X y=%02X sp=%02X psw=%02X%s\n",
                       got.PC, got.A, got.X, got.Y, got.S, got.P, memDiff.c_str());
                printf("  want pc=%04X a=%02X x=%02X y=%02X sp=%02X psw=%02X\n",
                       want.PC, want.A, want.X, want.Y, want.S, want.P);
                SPC700::Regs init; load(init, in);
                printf("  init pc=%04X a=%02X x=%02X y=%02X sp=%02X psw=%02X\n",
                       init.PC, init.A, init.X, init.Y, init.S, init.P);
                printf("  bus got: ");
                for (auto& g : bus.trace) if (g.kind == 'i') printf(" io"); else printf(" %c%04X:%02X", g.kind, g.addr, g.value & 0xFF);
                printf("\n  bus want:");
                for (const J& e : cyc.a) {
                    const std::string& k = e.a[2].s;
                    if (k == "wait") printf(" io");
                    else if (e.a[1].t == J::NUM) printf(" %c%04lX:%02lX", k[0], e.a[0].i(), e.a[1].i());
                    else printf(" %c%04lX:--", k[0], e.a[0].i());
                }
                printf("\n");
            }
        }
        const char* name = strrchr(argv[f], '/'); name = name ? name + 1 : argv[f];
        if (okState != n || okBus != n) {
            printf("%-8s state %5ld/%ld  bus %5ld/%ld\n", name, okState, n, okBus, n);
            failedFiles.push_back(name);
        }
        totalTests += n; totalState += okState; totalBus += okBus;
    }
    printf("\n%ld tests: state %ld (%.3f%%), state+bus %ld (%.3f%%); %zu files with failures\n",
           totalTests, totalState, totalTests ? 100.0 * totalState / totalTests : 0.0,
           totalBus, totalTests ? 100.0 * totalBus / totalTests : 0.0, failedFiles.size());
    return totalState == totalTests ? 0 : 1;
}
