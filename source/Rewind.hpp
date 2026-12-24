#ifndef REWIND_HPP
#define REWIND_HPP

/*
 * Rewind: a history of save states kept in memory while a game runs, one
 * every few seconds, each with a small picture of the screen. The rewind
 * menu (L1 on a pad) shows the pictures so you can pick a point to go back
 * to; quick rewind (R1) jumps back about five seconds.
 *
 * The states are the same data as a save-state file
 * (WarpNES::saveStateToBuffer). Nothing here depends on SDL, so other front
 * ends can use it too.
 */

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#ifdef WARPSNES
class WarpSNES;
typedef WarpSNES EmuCore;
#else
class WarpNES;
typedef WarpNES EmuCore;
#endif

class RewindHistory
{
public:
    // Thumbnails: the 256x240 picture at half size
    enum { THUMB_W = 128, THUMB_H = 120 };

    struct Snapshot
    {
        std::vector<uint8_t> state;      // save-state data
        std::vector<uint16_t> thumb;     // THUMB_W x THUMB_H, RGB565
        uint64_t frame;                  // emulated frame it was taken at
    };

    // intervalFrames: frames between snapshots; maxSnapshots: how many are
    // kept (the oldest go first); maxBytes: and no more memory than this for
    // all of them (0: no limit). A SNES state is about 260 KB, five times a
    // NES one, which matters on MS-DOS. If memory runs out anyway, the
    // oldest snapshots are let go and fewer are kept: rewind never stops
    // the game.
    RewindHistory(int intervalFrames = 60, int maxSnapshots = 300, size_t maxBytes = 0);

    void setLimits(int intervalFrames, int maxSnapshots, size_t maxBytes = 0);
    int intervalFrames() const { return interval; }
    size_t memoryUsed() const { return bytes; }   // by the snapshots now
    int maxSnapshots() const { return capacity; }

    // New game: forget everything
    void clear();

    // Call once per emulated frame, after the frame is drawn: takes a
    // snapshot when one is due. picture: 256x240 RGB565.
    void frameDone(EmuCore& engine, const uint16_t* picture);

    // Emulated frames since the game was loaded (ages are counted from it,
    // so time spent paused or in the menus doesn't count)
    uint64_t currentFrame() const { return frame; }

    // Oldest first
    size_t count() const { return snaps.size(); }
    const Snapshot& at(size_t i) const { return snaps[i]; }

    // Seconds between snapshot i and now (at 60 frames a second)
    int ageSeconds(size_t i) const;

    // Go back to snapshot i. The snapshots after it are dropped: playing
    // on from there is a new timeline. Returns false if the state didn't
    // load.
    bool rewindTo(EmuCore& engine, size_t i);

    // The newest snapshot at least `seconds` old (or the oldest there is);
    // -1 if there are none
    int indexSecondsAgo(int seconds) const;

    // A 256x240 RGB565 picture at THUMB_W x THUMB_H
    static void makeThumb(const uint16_t* picture, std::vector<uint16_t>& out);

    // Thumbnail files (save-state slots keep one next to them): the
    // THUMB_W x THUMB_H RGB565 picture as it is in memory
    static bool saveThumb(const std::string& path, const std::vector<uint16_t>& thumb);
    static bool loadThumb(const std::string& path, std::vector<uint16_t>& thumb);

private:
    std::deque<Snapshot> snaps;
    int interval, capacity;
    size_t maxBytes = 0, bytes = 0;   // bytes: what the snapshots take now
    static size_t sizeOf(const Snapshot& s)
    {
        return s.state.capacity() + s.thumb.capacity() * sizeof(uint16_t) + sizeof(Snapshot);
    }
    void dropOldest();
    uint64_t frame = 0;
    uint64_t lastSnapFrame = 0;
};

#endif // REWIND_HPP
