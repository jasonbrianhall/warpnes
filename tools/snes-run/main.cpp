// snes-run: WarpSNES without the front end.
//
//   snes-run game.sfc [options]
//     -f N            run N frames (default 300)
//     -s N file.png   save the picture after frame N (repeatable)
//     -h              print an FNV-1a hash of the picture after every
//                     frame that has -s, and of the last frame
//     -p F:D:BUTTONS  hold BUTTONS (letters of AB XY LR S=start E=select
//                     UDLR as ^ v < >) from frame F for D frames (repeatable)
//     -t              print how long the frames took
//     -r N            save state check: at frame N save a state, run 60
//                     frames, load it, run them again, compare the pictures
//
// The picture is the 256x240 one the front end shows.
#include "../../source/SNES/WarpSNES.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static uint32_t crcTable[256];
static uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFF)
{
    for (size_t i = 0; i < n; i++) c = crcTable[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static void put32(std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x);
}

static void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> b;
    put32(b, (uint32_t)data.size());
    b.insert(b.end(), type, type + 4);
    b.insert(b.end(), data.begin(), data.end());
    uint32_t c = crc32(b.data() + 4, b.size() - 4) ^ 0xFFFFFFFF;
    put32(b, c);
    fwrite(b.data(), 1, b.size(), f);
}

// RGB565 picture to an uncompressed (stored deflate) PNG
static bool savePNG(const char* path, const uint16_t* px, int w, int h)
{
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        for (int x = 0; x < w; x++) {
            uint16_t c = px[y * w + x];
            int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
            raw.push_back((uint8_t)((r << 3) | (r >> 2)));
            raw.push_back((uint8_t)((g << 2) | (g >> 4)));
            raw.push_back((uint8_t)((b << 3) | (b >> 2)));
        }
    }
    std::vector<uint8_t> z = { 0x78, 0x01 };
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(n & 0xFF); z.push_back(n >> 8);
        z.push_back(~n & 0xFF); z.push_back((~n >> 8) & 0xFF);
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    }
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    put32(z, (b << 16) | a);

    FILE* f = fopen(path, "wb");
    if (!f) return false;
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ihdr;
    put32(ihdr, w); put32(ihdr, h);
    ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(f, "IHDR", ihdr);
    chunk(f, "IDAT", z);
    chunk(f, "IEND", {});
    fclose(f);
    return true;
}

static uint32_t fnv(const uint16_t* p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i] & 0xFF; h *= 16777619u; h ^= p[i] >> 8; h *= 16777619u; }
    return h;
}

struct Press { int from, len; std::string buttons; };
struct Shot { int frame; std::string file; };

int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "usage: snes-run game.sfc [-f N] [-s N file.png] [-h] [-p F:D:BUTTONS] [-t]\n"); return 2; }
    int frames = 300;
    bool hash = false, timing = false;
    int stateCheck = -1;
    std::vector<Shot> shots;
    std::vector<Press> presses;
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        if (a == "-f" && i + 1 < argc) frames = atoi(argv[++i]);
        else if (a == "-s" && i + 2 < argc) { int n = atoi(argv[++i]); shots.push_back({ n, argv[++i] }); }
        else if (a == "-h") hash = true;
        else if (a == "-t") timing = true;
        else if (a == "-r" && i + 1 < argc) stateCheck = atoi(argv[++i]);
        else if (a == "-p" && i + 1 < argc) {
            Press p{};
            char b[64] = {};
            if (sscanf(argv[++i], "%d:%d:%63s", &p.from, &p.len, b) == 3) { p.buttons = b; presses.push_back(p); }
        } else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }

    static WarpSNES snes;   // big: keep it off the stack
    if (!snes.loadROM(argv[1])) { fprintf(stderr, "couldn't load %s\n", argv[1]); return 1; }
    snes.setAudioFormat(32000, true);
    std::vector<uint16_t> pic(WarpSNES::SCREEN_W * WarpSNES::SCREEN_H);
    std::vector<uint8_t> audio(4096);

    auto t0 = std::chrono::steady_clock::now();
    for (int f = 1; f <= frames; f++) {
        // buttons: index order of SNESPad::setButtonState
        bool held[12] = {};
        for (const Press& p : presses) {
            if (f < p.from || f >= p.from + p.len) continue;
            for (char c : p.buttons) {
                const char* keys = "ABES^v<>XYLR";
                const char* k = strchr(keys, c);
                if (k) held[k - keys] = true;
            }
        }
        for (int b = 0; b < 12; b++) snes.getController1().setButtonState(PLAYER_1, (ControllerButton)b, held[b]);
        snes.update();
        snes.audioCallback(audio.data(), (int)audio.size());
        for (const Shot& s : shots) {
            if (s.frame != f) continue;
            snes.render16(pic.data());
            if (!savePNG(s.file.c_str(), pic.data(), WarpSNES::SCREEN_W, WarpSNES::SCREEN_H))
                fprintf(stderr, "couldn't write %s\n", s.file.c_str());
            if (hash) printf("frame %d %08x %s\n", f, fnv(pic.data(), pic.size()), s.file.c_str());
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    if (stateCheck >= 0) {
        std::vector<uint8_t> st;
        if (!snes.saveStateToBuffer(st)) { printf("state: save failed\n"); return 1; }
        uint32_t h1 = 0, h2 = 0;
        for (int k = 0; k < 60; k++) { snes.update(); snes.audioCallback(audio.data(), (int)audio.size()); }
        snes.render16(pic.data()); h1 = fnv(pic.data(), pic.size());
        if (!snes.loadStateFromBuffer(st)) { printf("state: load failed\n"); return 1; }
        for (int k = 0; k < 60; k++) { snes.update(); snes.audioCallback(audio.data(), (int)audio.size()); }
        snes.render16(pic.data()); h2 = fnv(pic.data(), pic.size());
        printf("state: %zu bytes, after 60 frames %08x, again from the state %08x: %s\n",
               st.size(), h1, h2, h1 == h2 ? "same" : "DIFFERENT");
    }
    snes.render16(pic.data());
    if (hash) printf("frame %d %08x (last)\n", frames, fnv(pic.data(), pic.size()));
    if (timing) {
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        printf("%d frames in %.0f ms: %.2f ms a frame (%.0f fps)\n", frames, ms, ms / frames, frames * 1000.0 / ms);
    }
    const auto& r = snes.cpuCore().regs();
    printf("PC %02X:%04X%s\n", r.PB, r.PC, snes.cpuCore().stopped() ? " (stopped)" : "");
    return 0;
}
