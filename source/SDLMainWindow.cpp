#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_WIN32) && !defined(__DJGPP__)
#include <direct.h>   // _mkdir, _chdir
#endif
#include <iostream>
#include <string>
#include <vector>
#include <cctype>
#include <ctime>
#include <sys/stat.h>

#include <SDL2/SDL.h>
#ifdef __DJGPP__
// MS-DOS (SDL3's DOS port, through msdos/compat/SDL2/SDL.h): SDL_main sets up
// the near pointers SDL needs; the frame goes straight to the screen (DOSVideo).
#include <SDL3/SDL_main.h>
#include <crt0.h>
#include <cstdarg>
#include <climits>
#include <ctime>
#include <unistd.h>   // getcwd
#include <dpmi.h>     // _go32_dpmi_remaining_physical_memory
#include "DOSVideo.hpp"
#endif
#include "UserData.hpp"

#include "Core.hpp"   // WarpNES, or WarpSNES in the SNES build
#ifdef WARPSNES
#include "SNES/SnesStats.hpp"
#endif
#include "Emulation/ControllerSDL.hpp"
#include "Configuration.hpp"
#include "Volume.hpp"
#include "Constants.hpp"
#include "SDLCacheScaling.hpp"
#include "SDLGui.hpp"
#include "SDLInput.hpp"
#include "Rewind.hpp"
#include "PngWriter.hpp"
#ifndef __DJGPP__
#include "XBRZScaler.hpp"
#include "CrtMask.hpp"
#endif

// Settings of this front end (display mode, controls, game folder). Kept
// apart from CONFIG_FILE_NAME, whose key codes belong to the Allegro build.
// In the user's config folder (MS-DOS: the folder it was started from),
// like CONFIG_FILE_NAME; see UserData.hpp.
static std::string settingsFile = SETTINGS_FILE;
#define SDL_SETTINGS_FILE settingsFile

static SDLScalingCache* scalingCache = nullptr;
static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Texture* texture;
static SDL_Texture* scanlineTexture;
static EmuCore* smbEngine = nullptr;     // the running game (null: none loaded)
static GameGenie* gameGenie = nullptr;   // its Game Genie codes
static uint32_t renderBuffer[RENDER_WIDTH * RENDER_HEIGHT];
static uint16_t renderBuffer16[RENDER_WIDTH * RENDER_HEIGHT];
static uint16_t guiBuffer16[RENDER_WIDTH * RENDER_HEIGHT];   // picture + GUI

static SimpleINI settings;
static InputConfig input;

// Rewind: a snapshot every second ([rewind] interval_seconds), going back
// 5 minutes ([rewind] seconds). About 50 KB a NES snapshot, so 5 minutes is
// about 15 MB; a SNES one is about 260 KB. MS-DOS: as many as the free
// memory holds, measured when a game loads, with some left over for
// everything else ([rewind] max_kb sets a size instead).
static RewindHistory rewindHistory;
static int rewindEvery = 60, rewindCount = 300;   // frames between, how many
static size_t rewindMaxKB = 0;                      // [rewind] max_kb, 0: automatic
static void setRewindMemory(size_t heldBefore = 0);
static std::vector<uint16_t> rewindNowThumb;   // the screen when the rewind menu opened
static bool rewindWaitRelease = false;         // after the menu: buttons ignored until let go
static bool rewindMenuPressed = false, rewindQuickPressed = false;   // seen as events (quick taps)
// Resume at start ([general] auto_resume): the game is saved to slot 0 when
// quitting or switching games and loaded from it when opened again
static bool autoResumeOn = true;
// Fast forward while Tab (or [input] fast_forward_joy, a button of player
// 1's joystick) is held: [general] fast_forward_speed 2-4 times, 0 = as
// fast as it goes
static int ffSpeed = 3;
static int ffJoyButton = -1;
// Slow motion: ` (the key left of 1), Game > Slow Motion or [input]
// slow_motion_joy (a button of player 1's joystick) goes Off -> 1/2 -> 1/4
// -> Off. The game runs one frame in every 2 or 4, and its sound is
// stretched to match (lower, like a slowed-down tape). Not saved: a game
// always starts at normal speed. Holding Tab still fast-forwards.
static int slowFactor = 1;               // 1 (off), 2 or 4
static int slowJoyButton = -1;
static unsigned slowTick = 0;            // frames waited for the next slow one
static volatile int audioSlow = 1;       // read by the audio callback
static void cycleSlowMotion() { slowFactor = slowFactor == 1 ? 2 : slowFactor == 2 ? 4 : 1; slowTick = 0; }
static void autoSave();
static bool autoLoad();
static bool running = true;
static bool paused = false;
// Pause when the window loses focus ([general] pause_in_background, on by
// default): the game stops and the loop sleeps until the window is back
static bool pauseInBackgroundOn = true;
static bool windowFocused = true;
static bool backgroundPaused() { return pauseInBackgroundOn && !windowFocused; }
#ifdef WARPSNES
// Hold L and R together for a second: the rewind menu, as on the Switch
// ([input] lr_rewind_ms, 0 = off; Input > Hold L+R to Rewind). A shorter
// press still goes only to the game, and not with Select or Start held as
// well (many games reset on L+R+Select+Start).
static int lrRewindMs = 1000;
// Performance statistics (F10, Help > Statistics): off at every start; on,
// a few lines in the corner, new each second, and the same numbers added to
// snesstat.txt in the settings folder
static bool statsOn = false;
static void toggleStats();
// Frame skip (Video > Frame Skip, [video] frame_skip): -1 Auto, 0 Off, 1-3.
// A skipped frame runs the same (the game, the sound, the timing); only its
// picture isn't drawn or shown. Auto skips while the game is behind time, up
// to 4 frames in a row; 1-3 skip that many after each frame drawn. Auto on
// MS-DOS, Off elsewhere. Drawing is most of a SNES frame's work, so a machine
// (or DOSBox) that can't keep up plays at full speed with fewer frames shown
// instead of slowing down.
#ifdef __DJGPP__
static int frameSkipSetting = -1;
#else
static int frameSkipSetting = 0;
#endif
static int framesSkipped = 0;            // in a row, the frame just run included
static bool skipNextFrame = false;       // the next frame the game runs isn't drawn

// After each turn of the main loop: whether the next frame is drawn. Only
// while the game runs at its own speed (not in the menus, paused, in fast
// forward or slow motion); ran: a frame ran this turn (slow motion's turns in
// between run none); behind: the loop is past the time the next frame is due
static void chooseFrameSkip(bool allowed, bool ran, bool behind)
{
    if (!allowed || frameSkipSetting == 0) {
        skipNextFrame = false;
        framesSkipped = 0;
        return;
    }
    if (!ran) return;
    bool skip = frameSkipSetting < 0 ? behind && framesSkipped < 4 : framesSkipped < frameSkipSetting;
    framesSkipped = skip ? framesSkipped + 1 : 0;
    skipNextFrame = skip;
}
#endif

// Zapper (light gun, port 2), aimed with the mouse
static int volumePercent = 100;          // warpnes.ini [sound] volume, 0-100
static bool soundMuted = false;          // [sound] mute
static volatile int audioGain = 256;     // read by the audio callback (0-256)
static bool audioS16 = false;            // the device took 16-bit stereo (SNES core)
static int audioRate = 0;                // 0: no audio device

// Tell a new emulator what the audio device opened as
static void setCoreAudioFormat(EmuCore* engine)
{
#ifdef CORE_AUDIO_S16
    if (engine && audioRate) engine->setAudioFormat(audioRate, audioS16);
#else
    (void)engine;
#endif
}
// Keys pressed with Ctrl (shortcuts such as Ctrl+M): kept from the game until
// they are let go, so a shortcut doesn't also press a button (M is Turbo A)
static const int KEY_COUNT = 512;
static bool shortcutHeld[KEY_COUNT];
static int zapperSetting = 0;            // 0 auto, 1 on, 2 off (warpnes.ini [input] zapper)
static bool zapperLightGunGame = false;  // the loaded game is a known light-gun game
static int mousePicX = -1, mousePicY = -1; // mouse in picture coordinates (-1: none yet)

// Overscan correction (Video > Overscan): the edges of the picture that a TV
// hid are cropped off, and what is left is stretched back to the 256x240
// shape, as a TV filled its screen with it. NES and SNES alike: "Top/bottom"
// takes 8 lines off the top and the bottom (on the SNES, the black bands
// around its 224 lines, or the last lines of a 239-line game); "All edges"
// also takes 8 columns off each side, where NES games scroll new tiles in.
// The window sizes, the menus and the mouse stay as they are: only the game
// picture changes. warpnes.ini [video] overscan = 0, 1 or 2.
enum { OVERSCAN_OFF, OVERSCAN_TOPBOTTOM, OVERSCAN_ALL, OVERSCAN_COUNT };
static const char* const overscanNames[] = { "Off", "Top/bottom", "All edges" };
static const int OVERSCAN_LINES = 8, OVERSCAN_COLUMNS = 8;
static int overscanMode = OVERSCAN_OFF;
static int cropX() { return overscanMode == OVERSCAN_ALL ? OVERSCAN_COLUMNS : 0; }
static int cropY() { return overscanMode != OVERSCAN_OFF ? OVERSCAN_LINES : 0; }
static int visW() { return RENDER_WIDTH - 2 * cropX(); }    // the part of the frame shown
static int visH() { return RENDER_HEIGHT - 2 * cropY(); }

#ifdef __DJGPP__
// MS-DOS: the frame with the overscan edges cropped off and the rest
// stretched back to 256x240 (nearest neighbour: some lines and columns are
// shown twice); the frame itself when nothing is cropped. The other builds
// crop and stretch when they draw the texture.
static const uint16_t* overscanFrame(const uint16_t* frame)
{
    if (overscanMode == OVERSCAN_OFF) return frame;
    static uint16_t buf[RENDER_WIDTH * RENDER_HEIGHT];
    static int mapX[RENDER_WIDTH];
    int w = visW(), h = visH();
    for (int x = 0; x < RENDER_WIDTH; x++) mapX[x] = cropX() + x * w / RENDER_WIDTH;
    for (int y = 0; y < RENDER_HEIGHT; y++) {
        const uint16_t* s = frame + (cropY() + y * h / RENDER_HEIGHT) * RENDER_WIDTH;
        uint16_t* d = buf + y * RENDER_WIDTH;
        for (int x = 0; x < RENDER_WIDTH; x++) d[x] = s[mapX[x]];
    }
    return buf;
}
#endif
static bool mouseLeftDown = false;
static int triggerHold = 0;              // frames a short click still holds the trigger

// Light-gun games, recognised by file name (lower case)
static bool isLightGunGame(const std::string& path)
{
    std::string n = path;
    size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    for (auto& c : n) c = (char)tolower((unsigned char)c);
    static const char* names[] = {
        "duck hunt", "duckhunt", "duck_hunt", "hogan", "wild gunman", "wildgunman", "wild_gunman",
        "gumshoe", "barker bill", "shooting range", "freedom force", "mechanized attack",
        "to the earth", "chiller", "baby boomer", "laser invasion",
    };
    for (const char* k : names)
        if (n.find(k) != std::string::npos) return true;
    return false;
}

static bool zapperWanted()
{
    return zapperSetting == 1 || (zapperSetting == 0 && zapperLightGunGame);
}

// Four Score (players 3 and 4): 0 auto, 1 on, 2 off (warpnes.ini [input]
// four_score). Auto turns it on for games known to use it: by the NES 2.0
// header, or by file name (nesdev wiki's list of Four Score games).
// WarpSNES: the Super Multitap the same way (warpsnes.ini [input] multitap;
// Auto: by file name or header title, WarpSNES::romWantsMultitap).
static int fourScoreSetting = 0;
static bool fourScoreGame = false;

static bool isFourScoreGame(const std::string& path)
{
    std::string n = path;
    size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n = n.substr(slash + 1);
    for (auto& c : n) c = (char)tolower((unsigned char)c);
    static const char* names[] = {
        "gauntlet ii", "gauntlet 2", "nightmare on elm street", "bomberman ii", "bomberman 2",
        "golf power", "harlem globetrotters", "indy heat", "kings of the beach", "m.u.l.e",
        "fast break", "monster truck rally", "play action football", "nintendo world cup",
        "pro-am ii", "pro am ii", "pro-am 2", "rackets & rivals", "rackets and rivals", "roundball",
        "smash t.v", "smash tv", "super jeopardy", "super off road", "super off-road",
        "swords and serpents", "swords & serpents", "top players", "spike v", "championship v",
        "spot - the video game", "spot the video game", "wit's",
    };
    for (const char* k : names)
        if (n.find(k) != std::string::npos) return true;
    return false;
}

#ifdef WARPSNES
static const char* const FOUR_PLAYER_KEY = "multitap";
#else
static const char* const FOUR_PLAYER_KEY = "four_score";
#endif

static bool fourScoreWanted()
{
    return fourScoreSetting == 1 || (fourScoreSetting == 0 && fourScoreGame);
}
#ifndef __DJGPP__
static int windowScale = 3;
static bool fullscreen = false;
#endif

static void saveSettings()
{
    if (!settings.saveToFile(SDL_SETTINGS_FILE))
        printf("Couldn't save %s\n", SDL_SETTINGS_FILE.c_str());
}

// Conversion from 16-bit RGB565 to 32-bit ARGB8888
static void convertRGB565ToARGB8888(const uint16_t* src, uint32_t* dst, int width, int height)
{
    for (int i = 0; i < width * height; i++) {
        uint16_t pixel16 = src[i];
        uint8_t r = (pixel16 >> 11) & 0x1F;
        uint8_t g = (pixel16 >> 5) & 0x3F;
        uint8_t b = pixel16 & 0x1F;
        r = (r << 3) | (r >> 2);
        g = (g << 2) | (g >> 4);
        b = (b << 3) | (b >> 2);
        dst[i] = (0xFF << 24) | (r << 16) | (g << 8) | b;
    }
}

/**
 * SDL Audio callback function.
 */
// Slow motion: take 1/slow of the samples from the emulator and stretch
// them over the whole buffer (straight lines between them), so the sound
// plays slower and lower instead of breaking up
static void slowAudio(uint8_t* buffer, int len, int slow)
{
    static std::vector<uint8_t> src;
    static int phase = 0;                       // output frames since the newest sample
    static int16_t prev[2] = {0, 0}, cur[2] = {0, 0};
    int bpf = audioS16 ? 4 : 1, ch = audioS16 ? 2 : 1;
    int frames = len / bpf;
    if (phase >= slow) phase = 0;
    int need = 0;                               // new samples this buffer
    for (int i = 0, p = phase; i < frames; i++, p = (p + 1) % slow) if (p == 0) need++;
    src.resize((size_t)(need ? need : 1) * bpf);
    if (need) smbEngine->audioCallback(src.data(), need * bpf);
    int k = 0;
    for (int i = 0; i < frames; i++) {
        if (phase == 0) {
            for (int c = 0; c < ch; c++) {
                prev[c] = cur[c];
                cur[c] = audioS16 ? ((const int16_t*)src.data())[k * 2 + c] : (int8_t)src[k];
            }
            k++;
        }
        for (int c = 0; c < ch; c++) {
            int v = prev[c] + (cur[c] - prev[c]) * (phase + 1) / slow;
            if (audioS16) ((int16_t*)buffer)[i * 2 + c] = (int16_t)v;
            else buffer[i] = (uint8_t)(int8_t)v;
        }
        phase = (phase + 1) % slow;
    }
}

static void audioCallback(void* userdata, uint8_t* buffer, int len)
{
    if (smbEngine != nullptr)
    {
        int slow = audioSlow;
        if (slow > 1) slowAudio(buffer, len, slow);
        else smbEngine->audioCallback(buffer, len);
        if (audioS16) applyVolumeS16(buffer, len, audioGain);
        else applyVolumeS8(buffer, len, audioGain);
    }
    else
    {
        memset(buffer, 0, len);   // AUDIO_S8 / AUDIO_S16 silence
    }
}

#ifndef __DJGPP__
static void applyWindowMode()
{
    if (fullscreen) {
        SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP);
    } else {
        SDL_SetWindowFullscreen(window, 0);
        SDL_RestoreWindow(window);   // un-maximize, or the size doesn't take
        SDL_SetWindowSize(window, RENDER_WIDTH * windowScale, RENDER_HEIGHT * windowScale);
    }
}

// ---------------------------------------------------------------- picture options
// Like the GTK4 build's Scaling and Filters: how the 256x240 picture fills
// the (resizable) window. The menus are drawn on top, unfiltered and sharp.
enum { SCALE_FIT, SCALE_INTEGER, SCALE_STRETCH, SCALE_COUNT };
enum { SMOOTH_NEAREST, SMOOTH_SHARP, SMOOTH_LINEAR, SMOOTH_COUNT };
enum { FILTER_NONE, FILTER_XBRZ2, FILTER_XBRZ3, FILTER_XBRZ4, FILTER_SCANLINES, FILTER_CRT, FILTER_COUNT };
static const char* const scaleNames[] = { "Fit", "Integer", "Stretch" };
static const char* const smoothNames[] = { "Nearest", "Sharp bilinear", "Bilinear" };
static const char* const filterNames[] = { "None", "xBRZ 2x", "xBRZ 3x", "xBRZ 4x", "Scanlines", "CRT" };
static int scaleMode = SCALE_FIT;
static int smoothing = SMOOTH_SHARP;
static int filterMode = FILTER_NONE;
// xBRZ's scale (texture pixels per picture pixel), 1 for the other filters
static int xbrzFactor() { return filterMode >= FILTER_XBRZ2 && filterMode <= FILTER_XBRZ4 ? filterMode + 1 : 1; }

static SDL_Texture* overlayTex = nullptr;    // GUI and crosshair, with transparency
static SDL_Texture* prescaleTex = nullptr;   // sharp bilinear: whole-number nearest prescale
static int textureW = 0, textureH = 0, prescaleW = 0, prescaleH = 0;
static std::vector<uint32_t> filterBuffer;
// Scanlines and CRT (see CrtMask.hpp): the mask, and what it was made for
static SDL_Texture* crtMaskTex = nullptr;
static int crtMaskW = 0, crtMaskH = 0;
static int crtMaskFor[5] = { -1, -1, -1, -1, -1 };   // w, h, lines, nearest, look
static std::vector<uint32_t> crtMaskBuffer;
// The GUI layer is drawn overlayScale times larger than the picture, to
// about the picture's size on the screen, so its text (DejaVu Sans Mono,
// a TrueType font) is rendered at that size instead of being blown up
static std::vector<uint16_t> overlay16;
static std::vector<uint32_t> overlayBuffer;
static int overlayScale = 1, overlayTexW = 0, overlayTexH = 0;
static const uint16_t OVERLAY_KEY = 0xF81F;  // magenta: not a GUI colour; transparent
static const int MAX_OVERLAY_SCALE = 8;

// Where the picture goes in the renderer's output (pixels)
// Set when the renderer may have lost what the textures held (the
// picture and the menus are then uploaded again even if they didn't change)
static bool texturesLost = true;

static SDL_Rect pictureRect(int outW, int outH)
{
    SDL_Rect r;
    if (scaleMode == SCALE_STRETCH) { r.x = 0; r.y = 0; r.w = outW; r.h = outH; return r; }
    if (scaleMode == SCALE_INTEGER) {
        int k = SDL_max(1, SDL_min(outW / RENDER_WIDTH, outH / RENDER_HEIGHT));
        r.w = RENDER_WIDTH * k; r.h = RENDER_HEIGHT * k;
    } else {
        double k = SDL_min((double)outW / RENDER_WIDTH, (double)outH / RENDER_HEIGHT);
        r.w = (int)(RENDER_WIDTH * k + 0.5); r.h = (int)(RENDER_HEIGHT * k + 0.5);
    }
    r.x = (outW - r.w) / 2; r.y = (outH - r.h) / 2;
    return r;
}

// (Re)make a texture when the size it needs changes
static bool sizeTexture(SDL_Texture*& t, int& curW, int& curH, int w, int h, int access)
{
    if (t && curW == w && curH == h) return true;
    if (t) SDL_DestroyTexture(t);
    t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, access, w, h);
    curW = t ? w : 0; curH = t ? h : 0;
    return t != nullptr;
}

static void loadVideoOptions()
{
    scaleMode = settings.getInt("video", "scale_mode", SCALE_FIT);
    smoothing = settings.getInt("video", "smoothing", SMOOTH_SHARP);
    filterMode = settings.getInt("video", "filter", FILTER_NONE);
    if (scaleMode < 0 || scaleMode >= SCALE_COUNT) scaleMode = SCALE_FIT;
    if (smoothing < 0 || smoothing >= SMOOTH_COUNT) smoothing = SMOOTH_SHARP;
    if (filterMode < 0 || filterMode >= FILTER_COUNT) filterMode = FILTER_NONE;
}

// A clear GUI layer at the scale that matches the picture on the screen
// now (rounded up: a slightly larger layer scaled down looks better than
// a smaller one scaled up)
static void clearOverlay()
{
    int outW, outH;
    SDL_GetRendererOutputSize(renderer, &outW, &outH);
    SDL_Rect r = pictureRect(outW, outH);
    int k = (r.h + RENDER_HEIGHT - 1) / RENDER_HEIGHT;
    int kw = (r.w + RENDER_WIDTH - 1) / RENDER_WIDTH;
    k = SDL_max(1, SDL_min(MAX_OVERLAY_SCALE, SDL_max(k, kw)));
    overlayScale = k;
    overlay16.assign((size_t)RENDER_WIDTH * k * RENDER_HEIGHT * k, OVERLAY_KEY);
}
#endif

// ---------------------------------------------------------------- log
// MS-DOS: WARPNES.LOG in the starting folder, a line for each startup step
// and for games and states loaded and saved (-nolog turns it off). The file
// is opened and closed for every line: DOS only records a file's size when
// it is closed, so a file kept open comes out empty after a hang and reset.
#ifdef __DJGPP__
static bool logEnabled = true;
static char logPath[PATH_MAX + 16];

static void logStart()
{
    if (!logEnabled || !getcwd(logPath, PATH_MAX)) { logPath[0] = 0; return; }
    size_t n = strlen(logPath);
    if (n && logPath[n - 1] != '/' && logPath[n - 1] != '\\') strcat(logPath, "/");
#ifdef WARPSNES
    strcat(logPath, "WARPSNES.LOG");   // next to WarpNES's in the same folder
#else
    strcat(logPath, "WARPNES.LOG");
#endif
    FILE* f = fopen(logPath, "w");   // a new log each run
    if (f) fclose(f); else logPath[0] = 0;
}

static void logLine(const char* fmt, ...)
{
    if (!logPath[0]) return;
    FILE* f = fopen(logPath, "a");
    if (!f) return;
    time_t t = time(nullptr);
    char stamp[16];
    strftime(stamp, sizeof(stamp), "%H:%M:%S", localtime(&t));
    fprintf(f, "%s ", stamp);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}
#define LOG(...) logLine(__VA_ARGS__)
#else
#define LOG(...) ((void)0)
#endif

// ---------------------------------------------------------------- GUI host
class FrontendHost : public GuiHost
{
public:
    std::string lastVideoError;
    bool loadGame(const std::string& path) override
    {
        autoSave();   // the game being left, if any
        slowFactor = 1;   // a game starts at normal speed
        EmuCore* engine = new EmuCore();
        printf("Loading ROM: %s\n", path.c_str());
        if (!path.empty()) LOG("Load game: %s", path.c_str());
        bool loaded = false;
        try {
            loaded = engine->loadROM(path);
        } catch (const std::exception& e) {
            printf("Error reading %s: %s\n", path.c_str(), e.what());
            LOG("Error reading %s: %s", path.c_str(), e.what());
        }
        if (!loaded) {
            printf("Failed to load ROM file: %s\n", path.c_str());
            if (!path.empty()) LOG("Couldn't load game: %s", path.c_str());
            delete engine;
            return false;
        }
        setCoreAudioFormat(engine);
        engine->reset();
        // A fresh emulator per game: loading into the old one keeps some of
        // its state. The old one saves its battery RAM when deleted.
        SDL_LockAudio();
        EmuCore* old = smbEngine;
        smbEngine = engine;
        GameGenie* oldGG = gameGenie;
        gameGenie = new GameGenie(engine);
        SDL_UnlockAudio();
        delete oldGG;   // before its emulator
        delete old;
        if (gameGenie->loadCodesFromFile(ggFile()))
            printf("Loaded %zu Game Genie codes\n", gameGenie->getEnabledCodeCount());
        paused = false;
        zapperLightGunGame = isLightGunGame(path);
        engine->enableZapper(zapperWanted());
#ifdef WARPSNES
        fourScoreGame = engine->romWantsMultitap(path);
        engine->setMultitap(fourScoreWanted());
#else
        fourScoreGame = engine->romWantsFourScore() || isFourScoreGame(path);
        engine->setFourScore(fourScoreWanted());
#endif
        memset(renderBuffer16, 0, sizeof(renderBuffer16));
        size_t rewindHeld = rewindHistory.memoryUsed();
        rewindHistory.clear();   // its snapshots belong to the old game
        setRewindMemory(rewindHeld);
        autoLoad();
        LOG("Game loaded");
#ifndef __DJGPP__
        size_t slash = path.find_last_of("/\\");
        std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
        SDL_SetWindowTitle(window, (std::string(APP_TITLE) + " - " + name).c_str());
#endif
        return true;
    }
    bool gameLoaded() const override { return smbEngine != nullptr; }

    // Game Genie: every change is saved to <rom>.gg (loaded with the game)
    static std::string ggFile() { return userDataPath(smbEngine->getROMBaseName() + ".gg"); }
    void ggSave() { if (gameGenie && smbEngine) gameGenie->saveCodesToFile(ggFile()); }
    size_t ggCount() override { return gameGenie ? gameGenie->getCodeCount() : 0; }
    std::string ggCode(size_t i) override { return gameGenie ? gameGenie->getCodeInfo(i).code : ""; }
    bool ggEnabled(size_t i) override { return gameGenie && gameGenie->isCodeEnabled(i); }
    bool ggAdd(const std::string& code) override
    {
        if (!gameGenie || !gameGenie->addCode(code)) return false;
        ggSave();
        return true;
    }
    void ggToggle(size_t i) override { if (gameGenie && gameGenie->toggleCode(i)) ggSave(); }
    void ggRemove(size_t i) override { if (gameGenie && gameGenie->removeCodeByIndex(i)) ggSave(); }
    void ggClear() override { if (gameGenie) { gameGenie->clearAllCodes(); ggSave(); } }
    std::string ggDescription(size_t i) override
    {
        return gameGenie ? asciiFold(gameGenie->getCodeInfo(i).description) : "";
    }
    // The GUI font is ASCII: accented Latin letters lose their accents,
    // other characters show as one '?' each (not one per UTF-8 byte)
    static std::string asciiFold(const std::string& s)
    {
        // U+00C0..U+00FF
        static const char* latin1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
        std::string out;
        for (size_t i = 0; i < s.size(); ) {
            unsigned char c = (unsigned char)s[i];
            if (c < 0x80) { out += (char)c; i++; continue; }
            int len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
            uint32_t cp = (len == 2) ? ((c & 0x1F) << 6) | (i + 1 < s.size() ? (s[i + 1] & 0x3F) : 0) : 0;
            out += (cp >= 0xC0 && cp <= 0xFF) ? latin1[cp - 0xC0] : '?';
            i += len;
        }
        return out;
    }
    int ggImport(const std::string& path, int& skipped) override
    {
        skipped = 0;
        if (!gameGenie) return -1;
        int n = gameGenie->importNestopiaXML(path, &skipped);
        if (n > 0) ggSave();
        LOG("Import cheats: %s (%d codes, %d skipped)", path.c_str(), n, skipped);
        return n;
    }
    void resetGame() override { if (smbEngine) { LOG("Reset"); smbEngine->reset(); } }
    void saveState(int slot) override;
    bool loadState(int slot) override;
    void screenshot() override;
    void refreshStateInfo() override;
    long long stateSavedAt(int slot) override { return slot >= 1 && slot <= 4 ? slotSavedAt[slot] : 0; }
    const uint16_t* stateThumb(int slot) override
    {
        return slot >= 1 && slot <= 4 && !slotThumb[slot].empty() ? slotThumb[slot].data() : nullptr;
    }
    long long slotSavedAt[5] = {};
    std::vector<uint16_t> slotThumb[5];
    void quit() override { running = false; }
    int fastForwardSpeed() override { return ffSpeed; }
    void setFastForwardSpeed(int v) override
    {
        ffSpeed = v;
        settings.setInt("general", "fast_forward_speed", v);
        saveSettings();
    }
    int slowMotion() override { return slowFactor; }
    void cycleSlowMotion() override { ::cycleSlowMotion(); }
#ifdef WARPSNES
    int statsShown() override { return statsOn ? 1 : 0; }
    void toggleStats() override { ::toggleStats(); }
    int frameSkip() override { return frameSkipSetting; }
    void setFrameSkip(int v) override
    {
        frameSkipSetting = v;
        settings.setInt("video", "frame_skip", v);
        saveSettings();
    }
    bool lrRewind() override { return lrRewindMs > 0; }
    void setLrRewind(bool on) override
    {
        lrRewindMs = on ? 1000 : 0;
        settings.setInt("input", "lr_rewind_ms", lrRewindMs);
        saveSettings();
    }
#endif
    bool autoResume() override { return autoResumeOn; }
    void setAutoResume(bool on) override
    {
        autoResumeOn = on;
        settings.setInt("general", "auto_resume", on ? 1 : 0);
        saveSettings();
    }
    bool pauseInBackground() override { return pauseInBackgroundOn; }
    void setPauseInBackground(bool on) override
    {
        pauseInBackgroundOn = on;
        settings.setInt("general", "pause_in_background", on ? 1 : 0);
        saveSettings();
    }

    // Rewind (the menu is index count() = now)
    size_t rewindCount() override { return rewindHistory.count(); }
    const uint16_t* rewindThumb(size_t i) override
    {
        if (i < rewindHistory.count()) return rewindHistory.at(i).thumb.data();
        return rewindNowThumb.empty() ? nullptr : rewindNowThumb.data();
    }
    int rewindAge(size_t i) override { return (int)rewindHistory.ageSeconds(i); }
    void rewindTo(size_t i) override;
    void openRewindMenu();
    void quickRewind();

    const char* videoOption(int which) override
    {
        switch (which) {
#ifndef __DJGPP__
            case 0: return scaleNames[scaleMode];
            case 1: return smoothNames[smoothing];
            case 2: return filterNames[filterMode];
#endif
            case 3: return overscanNames[overscanMode];
        }
        return nullptr;
    }
    void cycleVideoOption(int which) override
    {
        switch (which) {
#ifndef __DJGPP__
            case 0: scaleMode = (scaleMode + 1) % SCALE_COUNT; settings.setInt("video", "scale_mode", scaleMode); break;
            case 1: smoothing = (smoothing + 1) % SMOOTH_COUNT; settings.setInt("video", "smoothing", smoothing); break;
            case 2: filterMode = (filterMode + 1) % FILTER_COUNT; settings.setInt("video", "filter", filterMode); break;
#endif
            case 3: overscanMode = (overscanMode + 1) % OVERSCAN_COUNT; settings.setInt("video", "overscan", overscanMode); break;
        }
        saveSettings();
    }

    int zapperSetting() override { return ::zapperSetting; }
    void setZapperSetting(int v) override
    {
        ::zapperSetting = v;
        settings.setInt("input", "zapper", v);
        saveSettings();
        if (smbEngine) smbEngine->enableZapper(zapperWanted());
    }
    bool zapperActive() override { return smbEngine && zapperWanted(); }

    int fourScoreSetting() override { return ::fourScoreSetting; }
    void setFourScoreSetting(int v) override
    {
        ::fourScoreSetting = v;
        settings.setInt("input", FOUR_PLAYER_KEY, v);
        saveSettings();
#ifdef WARPSNES
        if (smbEngine) smbEngine->setMultitap(fourScoreWanted());
#else
        if (smbEngine) smbEngine->setFourScore(fourScoreWanted());
#endif
    }
    bool fourScoreActive() override { return smbEngine && fourScoreWanted(); }

    int volume() override { return volumePercent; }
    void setVolume(int v) override
    {
        volumePercent = std::max(0, std::min(100, v));
        if (volumePercent > 0) soundMuted = false;   // turning it up unmutes
        saveSound();
    }
    bool muted() override { return soundMuted; }
    void setMuted(bool on) override { soundMuted = on; saveSound(); }
    void saveSound()
    {
        audioGain = volumeGain(volumePercent, soundMuted);
        settings.setInt("sound", "volume", volumePercent);
        settings.setInt("sound", "mute", soundMuted ? 1 : 0);
        saveSettings();
    }

#ifdef __DJGPP__
    int videoModeCount() override { return dos_mode_count(); }
    std::string videoModeName(int index) override
    {
        char buf[48];
        dos_mode_name(index, buf, sizeof(buf));
        return buf;
    }
    int currentVideoMode() override { return dos_current_mode(window); }
    std::string videoError() override { return lastVideoError; }
    bool setVideoMode(int index) override
    {
        if (!dos_set_mode(window, index)) {
            lastVideoError = SDL_GetError();
            return false;
        }
        char id[32];
        dos_mode_id(index, id, sizeof(id));
        settings.setString("video", "dos_mode", id);
        saveSettings();
        return true;
    }
#else
    // Window sizes 1x-5x, then full screen
    int videoModeCount() override { return 6; }
    std::string videoModeName(int index) override
    {
        if (index == 5) return "Full screen";
        int s = index + 1;
        return "Window " + std::to_string(s) + "x (" + std::to_string(RENDER_WIDTH * s) + "x" +
               std::to_string(RENDER_HEIGHT * s) + ")";
    }
    int currentVideoMode() override { return fullscreen ? 5 : windowScale - 1; }
    bool setVideoMode(int index) override
    {
        if (index < 0 || index > 5) return false;
        if (index == 5) fullscreen = true;
        else { fullscreen = false; windowScale = index + 1; }
        applyWindowMode();
        settings.setInt("video", "window_scale", windowScale);
        settings.setBool("video", "fullscreen", fullscreen);
        saveSettings();
        return true;
    }
#endif

    InputConfig& input() override { return ::input; }
    void inputChanged() override
    {
        ::input.save(settings);
        saveSettings();
        ::input.openJoysticks();
    }

    std::string gameDirectory() override { return settings.getString("files", "game_dir", ""); }
    void setGameDirectory(const std::string& dir) override
    {
        settings.setString("files", "game_dir", dir);
        saveSettings();
    }
};

static FrontendHost host;
static Gui gui(host);

#ifdef WARPSNES
static FILE* statsLog = nullptr;
static uint32_t statsShownAt = 0;

#ifdef __DJGPP__
static uint64_t statsClock() { return (uint64_t)SDL_GetPerformanceCounter(); }
#endif

static void toggleStats()
{
    statsOn = !statsOn;
    if (statsOn) {
#ifdef __DJGPP__
        // (SDL's clock: the TSC where the CPU has one, which keeps running
        // under vmdos; uclock() otherwise)
        SnesStats::setClock(statsClock, (uint64_t)SDL_GetPerformanceFrequency());
#endif
        SnesStats::enable(true);
        SnesStats::report();              // (from now)
        statsShownAt = SDL_GetTicks();
        gui.setStatsLines({ "Measuring..." });
        statsLog = fopen(userDataPath("snesstat.txt").c_str(), "a");
        if (statsLog) {
            fprintf(statsLog, "# %s\n", smbEngine ? smbEngine->getROMBaseName().c_str() : "");
            fflush(statsLog);
        }
    } else {
        SnesStats::enable(false);
        gui.setStatsLines({});
        if (statsLog) fclose(statsLog);
        statsLog = nullptr;
    }
}

// Each second: the numbers since the last time, on the screen and in the log
static void updateStats(uint32_t now)
{
    if (!statsOn || now - statsShownAt < 1000) return;
    statsShownAt = now;
    SnesStats::Report r = SnesStats::report();
    if (!r.frames) return;                // (paused or in the menus: keep the last numbers)
    gui.setStatsLines(SnesStats::screenLines(r, 60.0988));
    if (statsLog) {
        fprintf(statsLog, "%s\n", SnesStats::logLine(r).c_str());
        fflush(statsLog);
    }
}
#endif

// Save/load state, with an on-screen notice (the Gui is declared after the
// host, so these live out here)
// Save states are per game, like the GTK and Allegro versions:
// <game>.slot1.sav (on MS-DOS without long names WarpNES makes it 8.3)
static std::string stateFile(int slot)
{
    return smbEngine->getROMBaseName() + ".slot" + std::to_string(slot) + ".sav";
}

// A slot's picture: next to its state, .thm for .sav (MS-DOS: GAME1.THM)
static std::string thumbFile(int slot)
{
    std::string p = smbEngine->statePath(stateFile(slot));
    bool upper = p.size() >= 4 && p.compare(p.size() - 4, 4, ".SAV") == 0;
    return p.substr(0, p.size() >= 4 ? p.size() - 4 : p.size()) + (upper ? ".THM" : ".thm");
}

void FrontendHost::refreshStateInfo()
{
    for (int s = 1; s <= 4; s++) {
        slotSavedAt[s] = 0;
        slotThumb[s].clear();
        struct stat st;
        if (!smbEngine || stat(smbEngine->statePath(stateFile(s)).c_str(), &st) != 0) continue;
        slotSavedAt[s] = (long long)st.st_mtime;
        RewindHistory::loadThumb(thumbFile(s), slotThumb[s]);
    }
}

void FrontendHost::saveState(int slot)
{
    if (!smbEngine) { gui.showToast("No game loaded", Gui::TOAST_ERROR, SDL_GetTicks()); return; }
    LOG("Save state %d: %s", slot, stateFile(slot).c_str());
    smbEngine->saveState(stateFile(slot));
    std::vector<uint16_t> thumb;
    RewindHistory::makeThumb(renderBuffer16, thumb);   // the game's picture (menus are drawn elsewhere)
    RewindHistory::saveThumb(thumbFile(slot), thumb);
    printf("State %d saved\n", slot);
    LOG("State %d saved", slot);
    gui.showToast("State " + std::to_string(slot) + " saved", Gui::TOAST_SAVE, SDL_GetTicks());
}

bool FrontendHost::loadState(int slot)
{
    if (!smbEngine) { gui.showToast("No game loaded", Gui::TOAST_ERROR, SDL_GetTicks()); return false; }
    LOG("Load state %d: %s", slot, stateFile(slot).c_str());
    bool ok = smbEngine->loadState(stateFile(slot));
    printf(ok ? "State %d loaded\n" : "Failed to load state %d\n", slot);
    LOG(ok ? "State %d loaded" : "Couldn't load state %d", slot);
    gui.showToast(ok ? "State " + std::to_string(slot) + " loaded"
                     : "No save in slot " + std::to_string(slot),
                  ok ? Gui::TOAST_LOAD : Gui::TOAST_ERROR, SDL_GetTicks());
    return ok;
}

// Resume at start: slot 0 (on MS-DOS without long names, e.g. SUPERMA0.SAV)
static void autoSave()
{
    if (!autoResumeOn || !smbEngine) return;
    LOG("Auto save: %s", stateFile(0).c_str());
    smbEngine->saveState(stateFile(0));
}

static bool autoLoad()
{
    if (!autoResumeOn || !smbEngine) return false;
    if (!smbEngine->stateExists(stateFile(0))) return false;   // never played, or played with it off
    bool ok = smbEngine->loadState(stateFile(0));
    LOG(ok ? "Resumed" : "Couldn't resume");
    gui.showToast(ok ? "Resumed where you left off" : "Couldn't resume; starting over",
                  ok ? Gui::TOAST_LOAD : Gui::TOAST_ERROR, SDL_GetTicks());
    return ok;
}

// Screenshots (F12, or Game > Screenshot): the game's picture as a PNG, at
// the size the game draws it (256x240; with Video > Overscan on, the edges
// it crops are left out too), without the menus or the Zapper's crosshair.
// They go in a "screenshots" folder next to the save states, named after the
// game and the time: Super Mario Bros-20261229-104512.png. MS-DOS: in the
// folder WARPNES was started from, as SUPE0001.PNG, SUPE0002.PNG...
// [general] screenshot_folder: another folder.
static std::string screenshotFolder;   // [general] screenshot_folder ("": the default)

static bool fileExists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

static std::string screenshotPath()
{
    std::string game = smbEngine->getROMBaseName();
    size_t slash = game.find_last_of("/\\");
    if (slash != std::string::npos) game = game.substr(slash + 1);
    std::string dir = screenshotFolder;
#ifdef __DJGPP__
    if (dir.empty()) dir = userDataDir();
    else if (dir.back() != '/' && dir.back() != '\\') dir += "\\";
    std::string stem;
    for (char c : game) {
        if (stem.size() >= 4) break;
        if (isalnum((unsigned char)c)) stem += (char)toupper((unsigned char)c);
    }
    if (stem.empty()) stem = "SHOT";
    for (int n = 1; n <= 9999; n++) {
        char num[8];
        snprintf(num, sizeof(num), "%04d", n);
        std::string p = dir + stem + num + ".PNG";
        if (!fileExists(p)) return p;
    }
    return "";
#else
    if (dir.empty()) dir = userDataDir() + "screenshots";
    while (dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
#ifdef _WIN32
    _mkdir(dir.c_str());
    dir += "\\";
#else
    mkdir(dir.c_str(), 0755);
    dir += "/";
#endif
    for (auto& c : game)   // characters a file name can't have on Windows
        if (strchr("<>:\"|?*", c)) c = '_';
    char stamp[32];
    time_t now = time(nullptr);
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", localtime(&now));
    std::string p = dir + game + "-" + stamp + ".png";
    for (int n = 2; fileExists(p) && n < 100; n++)   // two in the same second
        p = dir + game + "-" + stamp + "-" + std::to_string(n) + ".png";
    return p;
#endif
}

void FrontendHost::screenshot()
{
    uint32_t now = SDL_GetTicks();
    if (!smbEngine) { gui.showToast("No game loaded", Gui::TOAST_ERROR, now); return; }
    int x0 = cropX(), y0 = cropY(), w = visW(), h = visH();
    std::vector<uint8_t> rgb((size_t)w * h * 3);
    for (int y = 0; y < h; y++) {
        const uint16_t* src = renderBuffer16 + (y0 + y) * RENDER_WIDTH + x0;
        uint8_t* dst = &rgb[(size_t)y * w * 3];
        for (int x = 0; x < w; x++) {
            uint16_t c = src[x];
            int r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
            *dst++ = (uint8_t)((r << 3) | (r >> 2));
            *dst++ = (uint8_t)((g << 2) | (g >> 4));
            *dst++ = (uint8_t)((b << 3) | (b >> 2));
        }
    }
    std::string path = screenshotPath();
    if (path.empty() || !writePNG(path.c_str(), w, h, rgb.data())) {
        printf("Couldn't save the screenshot %s\n", path.c_str());
        LOG("Couldn't save screenshot %s", path.c_str());
        gui.showToast("Couldn't save the screenshot", Gui::TOAST_ERROR, now);
        return;
    }
    printf("Screenshot saved: %s\n", path.c_str());
    LOG("Screenshot: %s", path.c_str());
    gui.showToast("Screenshot saved", Gui::TOAST_SAVE, now);
}

// Rewind: the menu (L1), and back about five seconds (R1)
void FrontendHost::rewindTo(size_t i)
{
    rewindWaitRelease = true;   // the button that chose doesn't go to the game
    if (!smbEngine || i >= rewindHistory.count()) return;   // "Now": carry on
    int secs = rewindHistory.ageSeconds(i);
    if (rewindHistory.rewindTo(*smbEngine, i)) {
        LOG("Rewind %d s", secs);
        gui.showToast("Rewound " + std::to_string(secs) + "s", Gui::TOAST_REWIND, SDL_GetTicks());
    } else {
        gui.showToast("Couldn't rewind", Gui::TOAST_ERROR, SDL_GetTicks());
    }
}

void FrontendHost::openRewindMenu()
{
    if (!smbEngine || gui.active()) return;
    if (rewindHistory.count() == 0) {
        gui.showToast("Nothing to rewind to yet", Gui::TOAST_ERROR, SDL_GetTicks());
        return;
    }
    RewindHistory::makeThumb(renderBuffer16, rewindNowThumb);
    gui.openRewind();
}

void FrontendHost::quickRewind()
{
    if (!smbEngine || gui.active()) return;
    int i = rewindHistory.indexSecondsAgo(5);
    if (i < 0) {
        gui.showToast("Nothing to rewind to yet", Gui::TOAST_ERROR, SDL_GetTicks());
        return;
    }
    int secs = rewindHistory.ageSeconds(i);
    if (rewindHistory.rewindTo(*smbEngine, i))
        gui.showToast("Back " + std::to_string(secs) + "s", Gui::TOAST_REWIND, SDL_GetTicks());
}

/**
 * Initialize libraries for use.
 */
// MS-DOS: each startup step goes on the screen and in WARPNES.LOG, so after
// a hang the last line of the log shows where it stopped
#ifdef __DJGPP__
#define STARTUP_STEP(name) (printf("Startup: %s\n", name), LOG("Startup: %s", name))
#else
#define STARTUP_STEP(name) ((void)0)
#endif

// How much memory rewind may use. MS-DOS: what is free when the game
// loads (the game itself already in memory), less a reserve for the
// rest of the program; more memory, a longer rewind. The memory the last
// game's snapshots had stays with the program, so it counts as free.
// Elsewhere there is plenty: only [rewind] max_kb, if set, limits it.
static void setRewindMemory(size_t heldBefore)
{
    size_t budget = rewindMaxKB * 1024;
#ifdef __DJGPP__
    if (!budget) {
        const size_t RESERVE = 4u << 20;   // 4 MB for SDL, the menus, saving states
        size_t freeBytes = (size_t)_go32_dpmi_remaining_physical_memory() + heldBefore;
        budget = freeBytes > RESERVE ? freeBytes - RESERVE : 1;   // 1: at most one snapshot
        LOG("Rewind: %u KB free, %u KB for snapshots", (unsigned)(freeBytes / 1024), (unsigned)(budget / 1024));
    }
#endif
    rewindHistory.setLimits(rewindEvery, rewindCount, budget);
}

static bool initialize()
{
    // Load the configuration
    Configuration::initialize(userDataPath(CONFIG_FILE_NAME));
    settings.loadFromFile(SDL_SETTINGS_FILE);
    input.load(settings);
    {
        int every = std::max(1, std::min(60, settings.getInt("rewind", "interval_seconds", 1)));
        int span = settings.getInt("rewind", "seconds", 300);
        span = std::max(every, std::min(3600, span));
        rewindEvery = every * 60;
        rewindCount = span / every;
        rewindMaxKB = (size_t)std::max(0, settings.getInt("rewind", "max_kb", 0));
        rewindHistory.setLimits(rewindEvery, rewindCount, rewindMaxKB * 1024);
    }
    zapperSetting = settings.getInt("input", "zapper", 0);
    if (zapperSetting < 0 || zapperSetting > 2) zapperSetting = 0;
    fourScoreSetting = settings.getInt("input", FOUR_PLAYER_KEY, 0);
    if (fourScoreSetting < 0 || fourScoreSetting > 2) fourScoreSetting = 0;
    overscanMode = settings.getInt("video", "overscan", OVERSCAN_OFF);
    if (overscanMode < 0 || overscanMode >= OVERSCAN_COUNT) overscanMode = OVERSCAN_OFF;
    volumePercent = std::max(0, std::min(100, settings.getInt("sound", "volume", 100)));
    soundMuted = settings.getInt("sound", "mute", 0) != 0;
    autoResumeOn = settings.getInt("general", "auto_resume", 1) != 0;
    pauseInBackgroundOn = settings.getInt("general", "pause_in_background", 1) != 0;
    screenshotFolder = settings.getString("general", "screenshot_folder", "");
#ifdef WARPSNES
    lrRewindMs = std::max(0, std::min(10000, settings.getInt("input", "lr_rewind_ms", 1000)));
    frameSkipSetting = settings.getInt("video", "frame_skip", frameSkipSetting);
    if (frameSkipSetting < -1 || frameSkipSetting > 3) frameSkipSetting = -1;
#endif
    ffSpeed = settings.getInt("general", "fast_forward_speed", 3);
    if (ffSpeed != 0 && (ffSpeed < 2 || ffSpeed > 4)) ffSpeed = 3;
    ffJoyButton = settings.getInt("input", "fast_forward_joy", -1);
    slowJoyButton = settings.getInt("input", "slow_motion_joy", -1);
    audioGain = volumeGain(volumePercent, soundMuted);

    // Initialize SDL with joystick support
    STARTUP_STEP("SDL_Init");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) < 0)
    {
        std::cout << "SDL_Init() failed during initialize(): " << SDL_GetError() << std::endl;
        return false;
    }

#ifdef __DJGPP__
    // MS-DOS: the window is the whole screen, in a VESA or VGA mode; there is
    // no SDL renderer, the frame is put on the screen by DOSVideo.cpp.
    STARTUP_STEP("video mode");
    std::string mode = settings.getString("video", "dos_mode", "");
    window = dos_create_window(APP_TITLE, mode.empty() ? nullptr : mode.c_str());
    if (window == nullptr)
    {
        std::cout << "dos_create_window() failed during initialize(): " << SDL_GetError() << std::endl;
        return false;
    }
#else
    windowScale = settings.getInt("video", "window_scale", Configuration::getRenderScale());
    if (windowScale < 1 || windowScale > 5) windowScale = 3;
    fullscreen = settings.getBool("video", "fullscreen", false);

    // Create the window
    window = SDL_CreateWindow(APP_TITLE,
                              SDL_WINDOWPOS_UNDEFINED,
                              SDL_WINDOWPOS_UNDEFINED,
                              RENDER_WIDTH * windowScale,
                              RENDER_HEIGHT * windowScale,
                              SDL_WINDOW_RESIZABLE);   // resizable: maximize button
    if (window == nullptr)
    {
        std::cout << "SDL_CreateWindow() failed during initialize(): " << SDL_GetError() << std::endl;
        return false;
    }
    if (fullscreen) applyWindowMode();

    // Setup the renderer and texture buffer
    renderer = SDL_CreateRenderer(window, -1, (Configuration::getVsyncEnabled() ? SDL_RENDERER_PRESENTVSYNC : 0) | SDL_RENDERER_ACCELERATED);
    if (renderer == nullptr)
    {
        std::cout << "SDL_CreateRenderer() failed during initialize(): " << SDL_GetError() << std::endl;
        return false;
    }

    // The picture is placed by pictureRect() (Video > Scaling), not by a
    // renderer logical size
    SDL_SetWindowMinimumSize(window, RENDER_WIDTH, RENDER_HEIGHT);
    loadVideoOptions();
    if (!sizeTexture(texture, textureW, textureH, RENDER_WIDTH, RENDER_HEIGHT, SDL_TEXTUREACCESS_STREAMING))
    {
        std::cout << "SDL_CreateTexture() failed during initialize(): " << SDL_GetError() << std::endl;
        return false;
    }

    // The GUI draws its own pointer, and only while the mouse is in use
    SDL_ShowCursor(SDL_DISABLE);
#endif // !__DJGPP__

    STARTUP_STEP("audio");
    if (Configuration::getAudioEnabled())
    {
        // Initialize audio
        SDL_AudioSpec desiredSpec;
        SDL_zero(desiredSpec);
        desiredSpec.freq = Configuration::getAudioFrequency();
        desiredSpec.format = AUDIO_S8;
        desiredSpec.channels = 1;
        desiredSpec.samples = 2048;
        desiredSpec.callback = audioCallback;
        desiredSpec.userdata = NULL;

        // No "obtained" spec: then SDL converts from exactly this format
        // (8-bit signed mono at the APU's rate) to whatever the device
        // uses. With one, SDL2 may hand the callback the device's own
        // format instead (on Windows, WASAPI's 32-bit float stereo), and
        // the 8-bit samples written into it come out as silence.
        bool opened = false;
#ifdef CORE_AUDIO_S16
        // The SNES core makes 16-bit stereo; 8-bit mono if that won't open
        desiredSpec.format = AUDIO_S16SYS;
        desiredSpec.channels = 2;
        opened = audioS16 = SDL_OpenAudio(&desiredSpec, NULL) == 0;
        if (!opened) {
            desiredSpec.format = AUDIO_S8;
            desiredSpec.channels = 1;
        }
#endif
        if (!opened && SDL_OpenAudio(&desiredSpec, NULL) < 0)
        {
            std::cout << "SDL_OpenAudio() failed, no sound: " << SDL_GetError() << std::endl;
            LOG("No sound: %s", SDL_GetError());
        }
        else
        {
            LOG("Sound: %d Hz, %s", desiredSpec.freq, audioS16 ? "16-bit stereo" : "8-bit mono");
            audioRate = desiredSpec.freq;
            setCoreAudioFormat(smbEngine);
            // Start playing audio
            SDL_PauseAudio(0);
        }
    }

#ifndef __DJGPP__
    scalingCache = new SDLScalingCache(renderer);
    scalingCache->initialize();
#endif

    STARTUP_STEP("joysticks");
    input.openJoysticks();
    return true;
}

/**
 * Shutdown libraries for exit.
 */
static void shutdown()
{
    LOG("Exit");
    SDL_CloseAudio();
    delete gameGenie;   // puts the ROM back first
    gameGenie = nullptr;
    delete smbEngine;   // saves battery RAM
    smbEngine = nullptr;

    input.closeJoysticks();

#ifndef __DJGPP__
    if (scalingCache) {
        delete scalingCache;
        scalingCache = nullptr;
    }
    SDL_DestroyTexture(scanlineTexture);
    if (overlayTex) SDL_DestroyTexture(overlayTex);
    if (prescaleTex) SDL_DestroyTexture(prescaleTex);
    if (crtMaskTex) SDL_DestroyTexture(crtMaskTex);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
#endif
    SDL_DestroyWindow(window);

    SDL_Quit();
}

#ifndef __DJGPP__
// Video > Filter "Scanlines" and "CRT": the mask over the picture just
// drawn into dst (see CrtMask.hpp)
static void drawCrtMask(crt::Look look, const SDL_Rect& dst, bool lost)
{
    int key[5] = { dst.w, dst.h, visH(), smoothing == SMOOTH_NEAREST, (int)look };
    bool remake = lost || !crtMaskTex || memcmp(key, crtMaskFor, sizeof(key)) != 0;
    if (remake) {
        int mw, mh;
        crt::mask(crtMaskBuffer, &mw, &mh, dst.w, dst.h, visH(), key[3] != 0, look);
        if (!sizeTexture(crtMaskTex, crtMaskW, crtMaskH, mw, mh, SDL_TEXTUREACCESS_STATIC)) return;
        SDL_UpdateTexture(crtMaskTex, NULL, crtMaskBuffer.data(), mw * (int)sizeof(uint32_t));
        memcpy(crtMaskFor, key, sizeof(key));
    }
    SDL_SetTextureBlendMode(crtMaskTex, SDL_BLENDMODE_MOD);
    SDL_SetTextureScaleMode(crtMaskTex, SDL_ScaleModeNearest);
    SDL_RenderCopy(renderer, crtMaskTex, NULL, &dst);
}
#endif

// Put a 256x240 RGB565 picture on the screen (Video > Overscan: less its
// edges, stretched back to 256x240)
static void present(const uint16_t* frame, const uint16_t* overlay = nullptr)
{
#ifdef __DJGPP__
    // MS-DOS: straight onto the VESA/VGA screen
    dos_present(window, overscanFrame(frame), RENDER_WIDTH, RENDER_HEIGHT);
#else
    int outW, outH;
    SDL_GetRendererOutputSize(renderer, &outW, &outH);
    SDL_Rect dst = pictureRect(outW, outH);

    // The game picture, through xBRZ (2x-4x) if it is the filter chosen, or
    // brightened for Scanlines and CRT when the picture is big enough for
    // them. Converted and uploaded only when it changed (paused, in the
    // menus and dialogs it stays the same)
    static uint16_t shownFrame[RENDER_WIDTH * RENDER_HEIGHT];
    static int shownFilter = -1;
    int f = xbrzFactor();
    bool crtOn = (filterMode == FILTER_SCANLINES || filterMode == FILTER_CRT) && crt::fits(dst.h, visH());
    crt::Look look = filterMode == FILTER_CRT ? crt::CRT : crt::SCANLINES;
    int filterKey = crtOn ? 100 + filterMode : f;
    int tw = RENDER_WIDTH * f, th = RENDER_HEIGHT * f;
    bool newTexture = !texture || textureW != tw || textureH != th;
    if (!sizeTexture(texture, textureW, textureH, tw, th, SDL_TEXTUREACCESS_STREAMING)) return;
    bool lost = texturesLost;
    texturesLost = false;
    if (lost || newTexture || shownFilter != filterKey || memcmp(shownFrame, frame, sizeof(shownFrame)) != 0) {
        memcpy(shownFrame, frame, sizeof(shownFrame));
        shownFilter = filterKey;
        convertRGB565ToARGB8888(frame, renderBuffer, RENDER_WIDTH, RENDER_HEIGHT);
        const uint32_t* pixels = renderBuffer;
        if (f > 1) {
            filterBuffer.resize((size_t)tw * th);
            xbrzStyleScale(f, renderBuffer, filterBuffer.data(), RENDER_WIDTH, RENDER_HEIGHT);
            pixels = filterBuffer.data();
        } else if (crtOn) {
            filterBuffer.resize((size_t)tw * th);
            crt::brighten(renderBuffer, filterBuffer.data(), filterBuffer.size(), look);
            pixels = filterBuffer.data();
        }
        SDL_UpdateTexture(texture, NULL, pixels, tw * (int)sizeof(uint32_t));
    }

    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // The part of the texture shown: all of it but the overscan edges
    // (texture pixels per picture pixel: f, then the prescale's k), drawn
    // into the 256x240-shaped dst all the same
    int sw = visW() * f, sh = visH() * f, sk = 1;
    SDL_Texture* src = texture;
    SDL_ScaleMode filterHow = smoothing == SMOOTH_NEAREST ? SDL_ScaleModeNearest : SDL_ScaleModeLinear;
    if (smoothing == SMOOTH_SHARP) {
        // Sharp bilinear: the largest whole-number scale with nearest
        // neighbour, then bilinear for the rest. Crisp pixels, all the same
        // size, at any window size.
        int k = SDL_min(dst.w / sw, dst.h / sh);
        if (dst.w % sw == 0 && dst.h % sh == 0 && dst.w / sw == dst.h / sh) {
            filterHow = SDL_ScaleModeNearest;   // exact multiple: nearest is perfect
        } else if (k >= 2 && SDL_RenderTargetSupported(renderer) &&
                   sizeTexture(prescaleTex, prescaleW, prescaleH, tw * k, th * k, SDL_TEXTUREACCESS_TARGET)) {
            SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest);
            SDL_SetRenderTarget(renderer, prescaleTex);
            SDL_RenderCopy(renderer, texture, NULL, NULL);
            SDL_SetRenderTarget(renderer, NULL);
            src = prescaleTex;
            sk = k;
        }
    }
    SDL_Rect shown = { cropX() * f * sk, cropY() * f * sk, sw * sk, sh * sk };
    SDL_SetTextureScaleMode(src, filterHow);
    SDL_RenderCopy(renderer, src, &shown, &dst);
    if (crtOn) drawCrtMask(look, dst, lost);

    // Menus, pointer and crosshair over it, sharp: the layer is drawn at
    // overlayScale, near the picture's size on the screen
    if (overlay) {
        // The menus mostly stay the same from frame to frame (the game
        // browser, a dialog): converted and uploaded only when they change.
        // The layer can be several megapixels in full screen.
        static std::vector<uint16_t> shownOverlay;
        int ow = RENDER_WIDTH * overlayScale, oh = RENDER_HEIGHT * overlayScale;
        size_t n = (size_t)ow * oh;
        bool newTexture = !overlayTex || overlayTexW != ow || overlayTexH != oh;
        if (sizeTexture(overlayTex, overlayTexW, overlayTexH, ow, oh, SDL_TEXTUREACCESS_STREAMING)) {
            if (lost || newTexture || shownOverlay.size() != n || memcmp(shownOverlay.data(), overlay, n * 2) != 0) {
                shownOverlay.assign(overlay, overlay + n);
                overlayBuffer.resize(n);
                for (size_t i = 0; i < n; i++) {
                    uint16_t c = overlay[i];
                    if (c == OVERLAY_KEY) { overlayBuffer[i] = 0; continue; }
                    uint32_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
                    overlayBuffer[i] = 0xFF000000u | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
                }
                SDL_UpdateTexture(overlayTex, NULL, overlayBuffer.data(), ow * (int)sizeof(uint32_t));
            }
            SDL_SetTextureBlendMode(overlayTex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(overlayTex, (dst.w == ow && dst.h == oh) ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
            SDL_RenderCopy(renderer, overlayTex, NULL, &dst);
        }
    }
    SDL_RenderPresent(renderer);
#endif
}

// Mouse position in picture coordinates
static void mouseToPicture(float x, float y, int* px, int* py)
{
#ifdef __DJGPP__
    dos_screen_to_picture(x, y, px, py);
#else
    // Window coordinates -> renderer output pixels -> picture
    int winW, winH, outW, outH;
    SDL_GetWindowSize(window, &winW, &winH);
    SDL_GetRendererOutputSize(renderer, &outW, &outH);
    float ox = winW > 0 ? x * outW / winW : x, oy = winH > 0 ? y * outH / winH : y;
    SDL_Rect r = pictureRect(outW, outH);
    *px = r.w > 0 ? (int)SDL_floor((ox - r.x) * RENDER_WIDTH / r.w) : -1;
    *py = r.h > 0 ? (int)SDL_floor((oy - r.y) * RENDER_HEIGHT / r.h) : -1;
#endif
}

// Keys that work while playing (the menus have their own)
static void hotkey(int sc, bool ctrl, bool shift)
{
    if (sc == SDL_SCANCODE_ESCAPE) { gui.open(); return; }
    if (ctrl && sc == SDL_SCANCODE_O) { gui.openGameBrowser(); return; }
    if (ctrl && sc == SDL_SCANCODE_R) { host.resetGame(); return; }
    if (ctrl && sc == SDL_SCANCODE_P) { paused = !paused; return; }
    if (ctrl && sc == SDL_SCANCODE_G) { if (smbEngine) gui.openGameGenie(); return; }
    if (ctrl && (sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS ||
                 sc == SDL_SCANCODE_MINUS || sc == SDL_SCANCODE_KP_MINUS || sc == SDL_SCANCODE_M)) {
        if (sc == SDL_SCANCODE_M) host.setMuted(!host.muted());
        else host.setVolume(host.volume() + ((sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS) ? 10 : -10));
        char msg[32];
        if (host.muted()) snprintf(msg, sizeof(msg), "Sound muted");
        else snprintf(msg, sizeof(msg), "Volume %d%%", host.volume());
        gui.showToast(msg, Gui::TOAST_SOUND, SDL_GetTicks());
        return;
    }
#ifdef WARPSNES
    if (sc == SDL_SCANCODE_F10) { toggleStats(); return; }
#endif
    if (sc >= SDL_SCANCODE_F5 && sc <= SDL_SCANCODE_F8) {
        int slot = sc - SDL_SCANCODE_F5 + 1;
        if (shift) host.loadState(slot); else host.saveState(slot);
        return;
    }
    if (sc == SDL_SCANCODE_F12) { host.screenshot(); return; }
    if (!ctrl && sc == SDL_SCANCODE_GRAVE && smbEngine) { cycleSlowMotion(); return; }
}

#ifndef __DJGPP__
// F11: full screen on and off, in the game and in the menus and dialogs
static void toggleFullscreen()
{
    host.setVideoMode(fullscreen ? windowScale - 1 : 5);
}
#endif

// Left button in the game (the GUI didn't take it): the Zapper's trigger
static void zapperButton(const GuiEvent& ge)
{
    if (ge.button != 1) return;
    if (ge.type == GuiEvent::MouseDown) {
        mouseLeftDown = true;
        triggerHold = 3;   // a quick click still holds the trigger for a few frames
    } else {
        mouseLeftDown = false;
    }
}

// Aim and trigger for this frame
static void updateZapper(bool playing)
{
    if (!smbEngine || !smbEngine->isZapperEnabled()) return;
    bool onPicture = mousePicX >= 0 && mousePicX < RENDER_WIDTH && mousePicY >= 0 && mousePicY < RENDER_HEIGHT;
    bool trigger = playing && (mouseLeftDown || triggerHold > 0);
    if (triggerHold > 0) triggerHold--;
    // Video > Overscan: the spot on the screen -> the spot in the frame
    int zx = cropX() + mousePicX * visW() / RENDER_WIDTH, zy = cropY() + mousePicY * visH() / RENDER_HEIGHT;
    smbEngine->setZapperState(onPicture ? zx : -1, onPicture ? zy : -1, trigger);
}

// Crosshair over the picture (only on what is shown, not what the Zapper sees)
static void drawCrosshair(uint16_t* buf, int scale = 1)
{
    if (!smbEngine || !smbEngine->isZapperEnabled()) return;
    int cx = mousePicX, cy = mousePicY;
    if (cx < 0 || cx >= RENDER_WIDTH || cy < 0 || cy >= RENDER_HEIGHT) return;
    const uint16_t red = 0xF800, black = 0x0000;
    auto put = [&](int x, int y, uint16_t c) {
        if (x < 0 || x >= RENDER_WIDTH || y < 0 || y >= RENDER_HEIGHT) return;
        for (int dy = 0; dy < scale; dy++)
            for (int dx = 0; dx < scale; dx++)
                buf[(y * scale + dy) * RENDER_WIDTH * scale + x * scale + dx] = c;
    };
    for (int d = 2; d <= 6; d++) {
        // black edges first, so the red shows on light backgrounds too
        put(cx - d, cy - 1, black); put(cx - d, cy + 1, black);
        put(cx + d, cy - 1, black); put(cx + d, cy + 1, black);
        put(cx - 1, cy - d, black); put(cx + 1, cy - d, black);
        put(cx - 1, cy + d, black); put(cx + 1, cy + d, black);
    }
    for (int d = 2; d <= 6; d++) {
        put(cx - d, cy, red); put(cx + d, cy, red);
        put(cx, cy - d, red); put(cx, cy + d, red);
    }
    put(cx, cy, red);
}

static void handleEvent(const SDL_Event& event, uint32_t now)
{
    GuiEvent ge;
    switch (event.type)
    {
    case SDL_QUIT:
        running = false;
        break;
#ifndef __DJGPP__
    case SDL_WINDOWEVENT:
        if (event.window.event == SDL_WINDOWEVENT_CLOSE) running = false;
        else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) windowFocused = false;
        else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) windowFocused = true;
        break;
    case SDL_RENDER_TARGETS_RESET:
    case SDL_RENDER_DEVICE_RESET:
        texturesLost = true;
        break;
#endif

    case SDL_KEYDOWN: {
#if SDL_MAJOR_VERSION >= 3
        int sc = event.key.scancode;
        int mod = event.key.mod;
#else
        int sc = event.key.keysym.scancode;
        int mod = event.key.keysym.mod;
#endif
        ge.type = GuiEvent::KeyDown;
        ge.scancode = sc;
        ge.ctrl = (mod & KMOD_CTRL) != 0;
        ge.shift = (mod & KMOD_SHIFT) != 0;
        ge.repeat = event.key.repeat != 0;
        // Alt+X quits, even with the menu open
        if ((mod & KMOD_ALT) && sc == SDL_SCANCODE_X) { running = false; break; }
#ifndef __DJGPP__
        // F11 works everywhere, the game browser and the other dialogs too
        if (sc == SDL_SCANCODE_F11) {
            if (!event.key.repeat) toggleFullscreen();
            break;
        }
#endif
        if (gui.active()) gui.handle(ge, now);
        else if (!event.key.repeat) {
            if (ge.ctrl && sc >= 0 && sc < KEY_COUNT) shortcutHeld[sc] = true;
            if (!ge.ctrl && input.keyIs(sc, REWIND_MENU)) rewindMenuPressed = true;
            if (!ge.ctrl && input.keyIs(sc, REWIND_QUICK)) rewindQuickPressed = true;
            hotkey(sc, ge.ctrl, ge.shift);
        }
        break;
    }

#if SDL_MAJOR_VERSION >= 3
    case SDL_EVENT_MOUSE_MOTION:
        ge.type = GuiEvent::MouseMove;
        mouseToPicture(event.motion.x, event.motion.y, &ge.x, &ge.y);
        mousePicX = ge.x; mousePicY = ge.y;
        gui.handle(ge, now);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        ge.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? GuiEvent::MouseDown : GuiEvent::MouseUp;
        ge.button = event.button.button;
        mouseToPicture(event.button.x, event.button.y, &ge.x, &ge.y);
        mousePicX = ge.x; mousePicY = ge.y;
        if (!gui.handle(ge, now)) zapperButton(ge);
        else if (ge.type == GuiEvent::MouseUp && ge.button == 1) mouseLeftDown = false;
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        float mx, my;
        SDL_GetMouseState(&mx, &my);
        ge.type = GuiEvent::MouseWheel;
        ge.wheel = event.wheel.y > 0 ? 1 : (event.wheel.y < 0 ? -1 : 0);
        mouseToPicture(mx, my, &ge.x, &ge.y);
        gui.handle(ge, now);
        break;
    }
    case SDL_EVENT_JOYSTICK_ADDED:
    case SDL_EVENT_JOYSTICK_REMOVED:
        input.openJoysticks();
        break;
#else
    case SDL_MOUSEMOTION:
        ge.type = GuiEvent::MouseMove;
        mouseToPicture((float)event.motion.x, (float)event.motion.y, &ge.x, &ge.y);
        mousePicX = ge.x; mousePicY = ge.y;
        gui.handle(ge, now);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        ge.type = event.type == SDL_MOUSEBUTTONDOWN ? GuiEvent::MouseDown : GuiEvent::MouseUp;
        ge.button = event.button.button;
        mouseToPicture((float)event.button.x, (float)event.button.y, &ge.x, &ge.y);
        mousePicX = ge.x; mousePicY = ge.y;
        if (!gui.handle(ge, now)) zapperButton(ge);
        else if (ge.type == GuiEvent::MouseUp && ge.button == 1) mouseLeftDown = false;
        break;
    case SDL_MOUSEWHEEL:
        // position: the GUI keeps the last one from the motion events
        ge.type = GuiEvent::MouseWheel;
        ge.wheel = event.wheel.y > 0 ? 1 : (event.wheel.y < 0 ? -1 : 0);
        ge.x = -1;
        gui.handle(ge, now);
        break;
    case SDL_JOYDEVICEADDED:
    case SDL_JOYDEVICEREMOVED:
        input.openJoysticks();
        break;
#endif

    case SDL_JOYBUTTONDOWN:
        // for "press a button" in the Input dialog
        if (gui.active()) {
            ge.type = GuiEvent::JoyButton;
            ge.joystick = input.joystickIndexFromID(event.jbutton.which);
            ge.button = event.jbutton.button;
            if (ge.joystick >= 0) gui.handle(ge, now);
        } else {
            int j = input.joystickIndexFromID(event.jbutton.which);
            if (input.joyButtonIs(j, event.jbutton.button, REWIND_MENU)) rewindMenuPressed = true;
            if (input.joyButtonIs(j, event.jbutton.button, REWIND_QUICK)) rewindQuickPressed = true;
        }
        break;

    default:
        break;
    }
}

// Rewind buttons (any player's): the menu and quick rewind while
// playing; in the menu, the pad's directions, A, B and the rewind button
// work it (the keyboard's come in as key events)
static void rewindButtons(uint32_t now)
{
    static bool wasHeld[INPUT_PLAYERS][INPUT_BINDINGS];   // keyboard and pad
    static bool padWas[INPUT_PLAYERS][INPUT_BINDINGS];    // pad only
    static uint32_t repeatAt = 0;

    int keyCount = 0;
    const Uint8* keys = (const Uint8*)SDL_GetKeyboardState(&keyCount);
    bool held[INPUT_PLAYERS][INPUT_BINDINGS], pad[INPUT_PLAYERS][INPUT_BINDINGS];
    for (int p = 0; p < INPUT_PLAYERS; p++) {
        input.held(p, keys, held[p]);
        input.held(p, nullptr, pad[p]);
    }
    auto pressed = [&](bool (*cur)[INPUT_BINDINGS], bool (*was)[INPUT_BINDINGS], int b) {
        for (int p = 0; p < INPUT_PLAYERS; p++)
            if (cur[p][b] && !was[p][b]) return true;
        return false;
    };
    auto anyPad = [&](int b) {
        for (int p = 0; p < INPUT_PLAYERS; p++)
            if (pad[p][b]) return true;
        return false;
    };

    if (gui.rewinding()) {
        auto send = [&](int sc, bool repeat) {
            GuiEvent ge;
            ge.type = GuiEvent::KeyDown;
            ge.scancode = sc;
            ge.repeat = repeat;
            gui.handle(ge, now);
        };
        // Left/right: once, then repeating while held
        // (up/down: 10 at a time)
        int sc = 0;
        if (anyPad(6)) sc = SDL_SCANCODE_LEFT;
        else if (anyPad(7)) sc = SDL_SCANCODE_RIGHT;
        else if (anyPad(4)) sc = SDL_SCANCODE_UP;
        else if (anyPad(5)) sc = SDL_SCANCODE_DOWN;
        bool newDir = pressed(pad, padWas, 4) || pressed(pad, padWas, 5) ||
                      pressed(pad, padWas, 6) || pressed(pad, padWas, 7);
        if (sc && newDir) { send(sc, false); repeatAt = now + 350; }
        else if (sc && (int32_t)(now - repeatAt) >= 0) { send(sc, true); repeatAt = now + 70; }
        if (pressed(pad, padWas, 0)) send(SDL_SCANCODE_RETURN, false);
        else if (pressed(pad, padWas, 1) || pressed(pad, padWas, REWIND_MENU)) send(SDL_SCANCODE_ESCAPE, false);
    } else if (!gui.active()) {
        if (pressed(held, wasHeld, REWIND_MENU) || rewindMenuPressed) host.openRewindMenu();
        else if (pressed(held, wasHeld, REWIND_QUICK) || rewindQuickPressed) host.quickRewind();
    }
#ifdef WARPSNES
    // L+R held (either player, pad or keys), without Select or Start
    static uint32_t lrSince = 0;
    static bool lrFired = false;   // once per hold: let go before it opens again
    bool lr = false;
    for (int p = 0; p < 2; p++)
        if (held[p][PAD_L] && held[p][PAD_R] && !held[p][2] && !held[p][3]) lr = true;
    if (!lr) {
        lrSince = 0;
        lrFired = false;
    } else if (lrRewindMs > 0 && !lrFired && !gui.active() && !rewindWaitRelease) {
        if (!lrSince) lrSince = now | 1;
        else if (now - lrSince >= (uint32_t)lrRewindMs) {
            lrFired = true;
            lrSince = 0;
            host.openRewindMenu();
        }
    } else {
        lrSince = 0;
    }
#endif
    rewindMenuPressed = rewindQuickPressed = false;
    memcpy(wasHeld, held, sizeof(held));
    memcpy(padWas, pad, sizeof(pad));
}

static void mainLoop()
{
    int progStartTime = SDL_GetTicks();
    int frame = 0;

    while (running)
    {
        uint32_t now = SDL_GetTicks();
        SDL_Event event;
#ifndef __DJGPP__
        // In the background: nothing runs, so sleep until something happens
        // (the window coming back, a repaint), redrawing a few times a second
        if (backgroundPaused()) {
#ifdef WARPSNES
            SnesStats::Scope idle(SnesStats::IDLE);
#endif
            SDL_WaitEventTimeout(nullptr, 250);
            now = SDL_GetTicks();
        }
#endif
        bool hadEvent = false;
        while (SDL_PollEvent(&event)) { handleEvent(event, now); hadEvent = true; }
        if (!running) break;
        bool halted = paused || backgroundPaused();
        bool gameRan = false;
#ifdef WARPSNES
        bool mayFrameSkip = false;       // the game runs at its own speed this turn
        bool frameNotDrawn = false;      // the frame run this turn was skipped
#endif

        // No game: the game browser stays up
        if (!smbEngine && !gui.active()) gui.openGameBrowser();

        if (smbEngine) rewindButtons(now);

        if (smbEngine && !gui.active() && !halted)
        {
            int keyCount = 0;
            const Uint8* sdlKeys = (const Uint8*)SDL_GetKeyboardState(&keyCount);
            static Uint8 keys[KEY_COUNT];
            for (int k = 0; k < KEY_COUNT; k++) {
                Uint8 down = k < keyCount ? sdlKeys[k] : 0;
                if (!down) shortcutHeld[k] = false;
                keys[k] = shortcutHeld[k] ? 0 : down;
            }
            // Fast forward: several frames to each one shown (Max: as many
            // as fit in most of a frame's time). The sound of the extra
            // frames mostly drops out: the APU's buffer only keeps the newest.
            bool ff = (keys[SDL_SCANCODE_TAB] && !shortcutHeld[SDL_SCANCODE_TAB]) ||
                      input.joyButtonHeld(input.player[0].joystick, ffJoyButton);
            // Slow motion's joystick button: a press goes to the next speed
            static bool slowJoyWas = false;
            bool slowJoy = input.joyButtonHeld(input.player[0].joystick, slowJoyButton);
            if (slowJoy && !slowJoyWas) cycleSlowMotion();
            slowJoyWas = slowJoy;
            int frames = ff ? (ffSpeed > 0 ? ffSpeed : 60) : 1;
            // Slow motion: a frame only every 2nd or 4th time round
            bool slow = !ff && slowFactor > 1;
            // Buttons pressed in the frames in between count for the next
            // one the game runs, so a quick tap isn't missed
            // (every player's: 3 and 4 too, for the Four Score)
            static bool slowLatch[INPUT_PLAYERS][PAD_BUTTONS];
            if (slow && slowTick++ % (unsigned)slowFactor != 0) {
                frames = 0;
                for (int p = 0; p < INPUT_PLAYERS; p++) {
                    bool held[PAD_BUTTONS];
                    input.read(p, keys, held);
                    for (int b = 0; b < PAD_BUTTONS; b++) slowLatch[p][b] |= held[b];
                }
            }
            audioSlow = slow ? slowFactor : 1;
#ifdef WARPSNES
            mayFrameSkip = !ff && !slow;
#endif
            uint32_t ffStart = SDL_GetTicks();
            gui.setFastForwardLabel(!ff ? "" : ffSpeed > 0 ? std::to_string(ffSpeed) + "x" : "Max");
            gui.setSlowMotionLabel(slow ? "1/" + std::to_string(slowFactor) : "");
            for (int step = 0; step < frames; step++) {
                if (ff && ffSpeed == 0 && step > 0 && SDL_GetTicks() - ffStart >= 14) break;
                // the NES buttons; WarpSNES: and X Y L R. Players 3 and 4:
                // the Four Score's pads (WarpSNES: the Multitap's).
                bool pads[INPUT_PLAYERS][PAD_BUTTONS];
                bool (&p1)[PAD_BUTTONS] = pads[0];
                bool (&p2)[PAD_BUTTONS] = pads[1];
                input.nextFrame();   // turbo A/B
                for (int p = 0; p < INPUT_PLAYERS; p++) {
                    input.read(p, keys, pads[p]);
                    for (int b = 0; b < PAD_BUTTONS; b++) {
                        pads[p][b] |= slowLatch[p][b];
                        slowLatch[p][b] = false;
                    }
                }
                // Just back from the rewind menu: wait for the buttons to be let go
                if (rewindWaitRelease) {
                    bool any = false;
                    for (int p = 0; p < INPUT_PLAYERS; p++)
                        for (int b = 0; b < PAD_BUTTONS; b++) any = any || pads[p][b];
                    if (any) memset(pads, 0, sizeof(pads));
                    else rewindWaitRelease = false;
                }
                // $4016 reads player 1 of controller 1, $4017 player 2 of controller 2
                auto& c1 = smbEngine->getController1();
                auto& c2 = smbEngine->getController2();
                for (int b = 0; b < PAD_BUTTONS; b++) {
                    c1.setButtonState(PLAYER_1, (ControllerButton)b, p1[b]);
                    c2.setButtonState(PLAYER_2, (ControllerButton)b, p2[b]);
                }
#ifdef WARPSNES
                // Players 3 and 4: the Multitap's pads (read only when it's on)
                auto& c3 = smbEngine->getController3();
                auto& c4 = smbEngine->getController4();
                for (int b = 0; b < PAD_BUTTONS; b++) {
                    c3.setButtonState(PLAYER_1, (ControllerButton)b, pads[2][b]);
                    c4.setButtonState(PLAYER_1, (ControllerButton)b, pads[3][b]);
                }
#else
                for (int p = 2; p < INPUT_PLAYERS; p++) {
                    uint8_t bits = 0;
                    for (int b = 0; b < NES_BUTTONS; b++) if (pads[p][b]) bits |= 1 << b;
                    smbEngine->setFourScoreButtons(p, bits);
                }
#endif
                updateZapper(true);
                gameRan = true;
#ifdef WARPSNES
                frameNotDrawn = mayFrameSkip && skipNextFrame;
                smbEngine->setSkipDraw(frameNotDrawn);
                smbEngine->update();
                if (!frameNotDrawn) smbEngine->render16(renderBuffer16);
#else
                smbEngine->update();
                smbEngine->render16(renderBuffer16);
#endif
                rewindHistory.frameDone(*smbEngine, renderBuffer16);
            }
        }
        else if (smbEngine)
        {
            updateZapper(false);   // menus up or paused: trigger released
        }
        if (!smbEngine || gui.active() || halted) { gui.setFastForwardLabel(""); gui.setSlowMotionLabel(""); }
        gui.setZapperMode(smbEngine && smbEngine->isZapperEnabled());

        gui.setPausedLabel(halted && smbEngine && !gui.active());
#ifdef WARPSNES
        updateStats(now);
#endif

#ifndef __DJGPP__
        // The game not running (no game, the menus or a dialog up, paused):
        // the picture only changes with input, a notice sliding in or a
        // blinking cursor, so it's drawn again on input or every 50 ms,
        // not 60 times a second (the GUI is a large layer in full screen)
        static uint32_t lastDrawn = 0;
        bool redraw = gameRan || hadEvent || gui.rewinding() || gui.animating(now) ||
                      now - lastDrawn >= 50;
        if (redraw) lastDrawn = now;
#else
        bool redraw = true;
#endif
#ifdef WARPSNES
        // Frame skip: the picture hasn't changed, so it isn't shown again
        // (the menus stop the game, so they never wait on this)
        if (frameNotDrawn && !gui.active()) redraw = false;
#endif
        if (!redraw) { /* nothing new to show */ }
        else if (gui.visible(now))
        {
            int y0 = 0, y1 = RENDER_HEIGHT;
#ifdef __DJGPP__
            dos_visible_lines(RENDER_HEIGHT, &y0, &y1);
#endif
#ifdef __DJGPP__
            int gs = dos_gui_scale(window, RENDER_WIDTH, RENDER_HEIGHT);
            if (gs > 1) {
                // Hicolor mode that enlarges the picture: enlarge it here and
                // draw the GUI at screen resolution (smooth text), instead of
                // drawing at 256x240 and having it all blown up blocky
                static std::vector<uint16_t> big;
                int bw = RENDER_WIDTH * gs;
                big.resize((size_t)bw * RENDER_HEIGHT * gs);
                const uint16_t* shown = overscanFrame(renderBuffer16);
                for (int y = 0; y < RENDER_HEIGHT; y++) {
                    const uint16_t* s = shown + y * RENDER_WIDTH;
                    uint16_t* d = &big[(size_t)y * gs * bw];
                    for (int x = 0; x < RENDER_WIDTH; x++)
                        for (int k = 0; k < gs; k++) *d++ = s[x];
                    for (int k = 1; k < gs; k++)
                        memcpy(&big[((size_t)y * gs + k) * bw], &big[(size_t)y * gs * bw], bw * 2);
                }
                if (!gui.active()) drawCrosshair(big.data(), gs);
                gui.draw(big.data(), RENDER_WIDTH, RENDER_HEIGHT, y0, y1, now, gs);
                dos_present_scaled(window, big.data(), RENDER_WIDTH, RENDER_HEIGHT, gs);
            } else {
                memcpy(guiBuffer16, overscanFrame(renderBuffer16), sizeof(guiBuffer16));
                if (!gui.active()) drawCrosshair(guiBuffer16);
                gui.draw(guiBuffer16, RENDER_WIDTH, RENDER_HEIGHT, y0, y1, now);
                dos_present(window, guiBuffer16, RENDER_WIDTH, RENDER_HEIGHT);
            }
#else
            // On their own layer, so smoothing and filters leave them sharp
            clearOverlay();
            if (!gui.active()) drawCrosshair(overlay16.data(), overlayScale);
            gui.draw(overlay16.data(), RENDER_WIDTH, RENDER_HEIGHT, y0, y1, now, overlayScale);
            present(renderBuffer16, overlay16.data());
#endif
        }
        else if (smbEngine && smbEngine->isZapperEnabled())
        {
#ifdef __DJGPP__
            memcpy(guiBuffer16, overscanFrame(renderBuffer16), sizeof(guiBuffer16));
            drawCrosshair(guiBuffer16);
            dos_present(window, guiBuffer16, RENDER_WIDTH, RENDER_HEIGHT);
#else
            clearOverlay();
            drawCrosshair(overlay16.data(), overlayScale);
            present(renderBuffer16, overlay16.data());
#endif
        }
        else
        {
            present(renderBuffer16);
        }

        // Frame timing
        int nowTicks = SDL_GetTicks();
        int delay = progStartTime + int(double(frame) * double(MS_PER_SEC) / double(Configuration::getFrameRate())) - nowTicks;
        if (delay > 0)
        {
            // Never sleep long at once, even if the clock misbehaves
#ifdef WARPSNES
            SnesStats::Scope idle(SnesStats::IDLE);
#endif
            SDL_Delay(delay > 100 ? 100 : delay);
        }
        else
        {
#ifdef WARPSNES
            // Frame skip on: a little behind, the skipped frames catch the
            // time up; it's only given up when more than 5 frames behind
            bool catchUp = frameSkipSetting != 0 && mayFrameSkip &&
                           delay >= -5 * MS_PER_SEC / Configuration::getFrameRate();
#else
            bool catchUp = false;
#endif
            if (!catchUp)
            {
                frame = 0;
                progStartTime = nowTicks;
            }
        }
        frame++;
#ifdef WARPSNES
        chooseFrameSkip(mayFrameSkip && smbEngine && !gui.active() && !halted, gameRan, delay < 0);
#endif
    }
}


int main(int argc, char** argv)
{
    // Arguments: the game to load, and -nolog (MS-DOS: no WARPNES.LOG)
    std::string game;
    bool noGame = true;
    for (int i = 1; i < argc; i++)
    {
        std::string a = argv[i];
        std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return (char)tolower(c); });
        if (a == "-nolog" || a == "--nolog" || a == "/nolog")
        {
#ifdef __DJGPP__
            logEnabled = false;
#endif
        }
        else if (noGame)
        {
            game = argv[i];
            noGame = false;
        }
    }

#ifdef __DJGPP__
    // First, before anything is printed (setvbuf after output is undefined)
    setvbuf(stdout, NULL, _IONBF, 0); // WARPNES ROM.NES > LOG.TXT keeps everything, even after a crash
    printf(APP_TITLE " starting\n");
    logStart();   // in the starting folder, before the browser moves
    LOG(APP_TITLE " starting%s%s", noGame ? "" : ": ", game.c_str());
#endif
    userDataDir();   // MS-DOS: remember the starting folder before the browser moves
    settingsFile = userDataPath(SETTINGS_FILE);
#ifdef __DJGPP__
    // Long file names when DOS has them (Windows 9x, DOSLFN; SET LFN=N turns
    // them off); show short names as they are rather than lowercased
    _crt0_startup_flags |= _CRT0_FLAG_PRESERVE_FILENAME_CASE;
#endif

    bool started = false;
    try {
        if (!initialize())
        {
            std::cout << "Failed to initialize. Please check previous error messages for more information. The program will now exit.\n";
            return -1;
        }
        started = true;

        // A game on the command line. Without one, start exactly as if one had
        // been given that can't be loaded: the same steps, the game browser and a
        // message box over it (on MS-DOS, starting with no argument could hang
        // on some machines, while a bad argument never did)
        STARTUP_STEP("first game");
        if (!host.loadGame(game))
        {
            STARTUP_STEP("game browser");
            gui.openGameBrowser();
            if (noGame)
                gui.showMessage("Load Game", "Choose a game to play.");
            else
                gui.showMessage("Error", "Couldn't load " + game);
        }

        STARTUP_STEP("main loop");
        mainLoop();
        autoSave();
    } catch (const std::exception& e) {
        // An error nothing else caught: say what it was (and, on MS-DOS, in
        // the log) and close SDL properly, instead of an abort that leaves
        // the Sound Blaster's interrupt pointing into a dead program
        printf("Error: %s\n", e.what());
        LOG("Error: %s", e.what());
        if (started) shutdown();
        return 1;
    } catch (...) {
        printf("Error: unknown exception\n");
        LOG("Error: unknown exception");
        if (started) shutdown();
        return 1;
    }

    shutdown();

    return 0;
}
