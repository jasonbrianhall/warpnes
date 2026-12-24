// End-to-end check of WarpSNES's sound side (SNESAPU: SPC700 + IPL ROM +
// timers + DSP + resampler), with no ROM: plays the main CPU's part itself.
//
//  1. Uploads a small SPC700 program through the IPL ROM's port protocol,
//     as a game's sound driver loader does.
//  2. The program sets up voice 0 to loop a 32-sample sine (BRR) at pitch
//     $1000, i.e. 32040 / 32 = 1001 Hz, and counts timer 0 ticks (100 a
//     second) out to port 0.
//  3. Runs two seconds of frames and checks: the port count, the output's
//     frequency (zero crossings) and level, and the output rate.
//
// Build: make; run: ./apu-test (exit status 0 when every check passes)

#include "../../source/SNES/APU.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

static SNESAPU apu;
static uint64_t clk = 0;                  // the "main CPU's" master clock
static const uint64_t FRAME = 262 * 1364;  // NTSC

static uint8_t rd(int port) { clk += 200; return apu.cpuRead(port, clk); }
static void wr(int port, uint8_t v) { clk += 200; apu.cpuWrite(port, v, clk); }
static bool waitPort(int port, uint8_t v)
{
    for (int i = 0; i < 100000; i++) if (rd(port) == v) return true;
    return false;
}

static int fails = 0;
static void check(bool ok, const char* what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

// BRR: a loop of n blocks holding one sine cycle of 16 * n samples
static std::vector<uint8_t> sineBRR(int blocks, double amp)
{
    std::vector<uint8_t> b;
    int n = 16 * blocks;
    for (int k = 0; k < blocks; k++) {
        uint8_t header = (11 << 4) | (k == blocks - 1 ? 3 : 0);  // scale 11, filter 0
        b.push_back(header);
        for (int j = 0; j < 16; j += 2) {
            int nib[2];
            for (int h = 0; h < 2; h++) {
                double s = amp * sin(2 * M_PI * (k * 16 + j + h) / n);
                int q = (int)lround(s / 1024.0);          // (q << 11) >> 1 = q * 1024
                nib[h] = q < -8 ? -8 : (q > 7 ? 7 : q);
            }
            b.push_back(((nib[0] & 15) << 4) | (nib[1] & 15));
        }
    }
    return b;
}

int main()
{
    apu.reset(false);
    apu.setOutput(48000, true);

    // ---- the SPC700 program, at $0200: directory, BRR, code
    std::vector<uint8_t> mem(0x300, 0);         // $0200-$04FF
    mem[0] = 0x00; mem[1] = 0x03; mem[2] = 0x00; mem[3] = 0x03;   // sample 0: start/loop $0300
    std::vector<uint8_t> brr = sineBRR(2, 7000);
    for (size_t i = 0; i < brr.size(); i++) mem[0x100 + i] = brr[i];
    std::vector<uint8_t> code;
    auto dspw = [&](uint8_t reg, uint8_t v) {
        uint8_t c[] = { 0x8F, reg, 0xF2, 0x8F, v, 0xF3 };       // MOV $F2,#reg / MOV $F3,#v
        code.insert(code.end(), c, c + 6);
    };
    dspw(0x6C, 0x20);   // FLG: out of reset, unmuted, no echo writes
    dspw(0x5D, 0x02);   // DIR $0200
    dspw(0x00, 0x7F); dspw(0x01, 0x7F);         // voice 0 volume
    dspw(0x02, 0x00); dspw(0x03, 0x10);         // pitch $1000
    dspw(0x04, 0x00);                           // sample 0
    dspw(0x05, 0x8F); dspw(0x06, 0xE0);         // ADSR: fastest attack, sustain level 7, no release
    dspw(0x0C, 0x7F); dspw(0x1C, 0x7F);         // main volume
    dspw(0x2C, 0x00); dspw(0x3C, 0x00);         // echo volume
    dspw(0x2D, 0x00); dspw(0x3D, 0x00); dspw(0x4D, 0x00);
    dspw(0x5C, 0x00);
    dspw(0x4C, 0x01);   // KON voice 0
    uint8_t tail[] = {
        0x8F, 80, 0xFA,     // MOV $FA,#80     timer 0: 8 kHz / 80 = 100 Hz
        0x8F, 0x00, 0x10,   // MOV $10,#0
        0x8F, 0x01, 0xF1,   // MOV $F1,#$01    start timer 0 (and hide the IPL ROM)
        // loop:
        0xE4, 0xFD,         // MOV A,$FD       ticks since the last read
        0x60,               // CLRC
        0x84, 0x10,         // ADC A,$10
        0xC4, 0x10,         // MOV $10,A
        0xC4, 0xF4,         // MOV $F4,A       out to port 0
        0x2F, 0xF5,         // BRA loop
    };
    code.insert(code.end(), tail, tail + sizeof tail);
    for (size_t i = 0; i < code.size(); i++) mem[0x200 + i] = code[i];

    // ---- upload through the IPL ROM
    check(waitPort(0, 0xAA) && rd(1) == 0xBB, "IPL ROM says it's ready ($AA $BB)");
    wr(1, 1); wr(2, 0x00); wr(3, 0x02); wr(0, 0xCC);
    bool ok = waitPort(0, 0xCC);
    for (size_t i = 0; ok && i < mem.size(); i++) {
        wr(1, mem[i]);
        wr(0, (uint8_t)i);
        ok = waitPort(0, (uint8_t)i);
    }
    check(ok, "upload of 768 bytes acknowledged byte by byte");
    uint8_t kick = (uint8_t)(mem.size() + 1);
    if (!kick) kick++;
    wr(1, 0); wr(2, 0x00); wr(3, 0x04); wr(0, kick);    // run from $0400
    check(waitPort(0, kick), "jump to the uploaded program acknowledged");
    bool same = true;
    for (size_t i = 0; i < mem.size(); i++) same = same && apu.bus().ram[0x200 + i] == mem[i];
    check(same, "audio RAM holds the uploaded bytes");

    // ---- run two seconds
    uint64_t start = clk - clk % FRAME + FRAME;
    std::vector<int16_t> out;
    std::vector<uint8_t> buf(4096);
    double seconds = 2.0;
    int frames = (int)lround(seconds * 21477272.0 / FRAME);
    uint8_t port0At1s = 0;
    for (int f = 1; f <= frames; f++) {
        apu.endFrame(start + f * FRAME);
        if (f == frames / 2) port0At1s = apu.cpuRead(0, start + f * FRAME);
        apu.mix(buf.data(), 800 * 4);         // what an audio device would take
        const int16_t* s = (const int16_t*)buf.data();
        out.insert(out.end(), s, s + 1600);
    }
    uint8_t port0 = apu.cpuRead(0, start + frames * FRAME);
    int ticks = (uint8_t)(port0 - port0At1s);
    printf("      timer 0 ticks in the second second: %d (want 100)\n", ticks);
    check(ticks >= 99 && ticks <= 101, "timer 0 counts at 100 Hz");

    // Skip the first half second (start-up), then measure the left channel
    size_t from = 48000 / 2 * 2;
    int crossings = 0, peak = 0;
    for (size_t i = from + 2; i < out.size(); i += 2) {
        if ((out[i - 2] < 0) != (out[i] < 0)) crossings++;
        peak = std::max(peak, abs((int)out[i]));
    }
    double secs = (out.size() - from) / 2 / 48000.0;
    double hz = crossings / 2.0 / secs;
    printf("      tone: %.1f Hz (want 1001.25), peak %d\n", hz, peak);
    check(fabs(hz - 1001.25) < 5, "voice 0 plays its sample at the right pitch");
    check(peak > 2000 && peak < 32767, "output level is sensible");
    bool stereoSame = true;
    for (size_t i = from; i < out.size(); i += 2) stereoSame = stereoSame && out[i] == out[i + 1];
    check(stereoSame, "left and right match for a centred voice");

    printf("\n%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails ? 1 : 0;
}
