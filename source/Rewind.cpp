/*
 * Rewind history. See Rewind.hpp.
 */
#include "Rewind.hpp"
#include "Emulation/WarpNES.hpp"

#include <algorithm>
#include <cstdio>

static const int PICTURE_W = 256, PICTURE_H = 240;

RewindHistory::RewindHistory(int intervalFrames, int maxSnapshots)
{
    setLimits(intervalFrames, maxSnapshots);
}

void RewindHistory::setLimits(int intervalFrames, int maxSnapshots)
{
    interval = std::max(1, intervalFrames);
    capacity = std::max(1, maxSnapshots);
    while ((int)snaps.size() > capacity) snaps.pop_front();
}

void RewindHistory::clear()
{
    snaps.clear();
    frame = 0;
    lastSnapFrame = 0;
}

void RewindHistory::frameDone(WarpNES& engine, const uint16_t* picture)
{
    frame++;
    // The first one a second in (past the blank screen at power on), then
    // every interval frames
    bool due = snaps.empty() ? frame >= 60 && frame - lastSnapFrame >= 60
                             : frame - lastSnapFrame >= (uint64_t)interval;
    if (!due) return;

    Snapshot s;
    if (!engine.saveStateToBuffer(s.state)) return;
    makeThumb(picture, s.thumb);
    s.frame = frame;
    lastSnapFrame = frame;
    if ((int)snaps.size() >= capacity) {
        // reuse the oldest one's memory
        Snapshot old = std::move(snaps.front());
        snaps.pop_front();
        old.state.swap(s.state);
        old.thumb.swap(s.thumb);
        old.frame = s.frame;
        snaps.push_back(std::move(old));
    } else {
        snaps.push_back(std::move(s));
    }
}

int RewindHistory::ageSeconds(size_t i) const
{
    if (i >= snaps.size()) return 0;
    return (int)((frame - snaps[i].frame + 30) / 60);
}

bool RewindHistory::rewindTo(WarpNES& engine, size_t i)
{
    if (i >= snaps.size()) return false;
    if (!engine.loadStateFromBuffer(snaps[i].state)) return false;
    // Back to the time of that snapshot; later ones are another timeline
    frame = snaps[i].frame;
    lastSnapFrame = frame;
    snaps.erase(snaps.begin() + i + 1, snaps.end());
    return true;
}

int RewindHistory::indexSecondsAgo(int seconds) const
{
    if (snaps.empty()) return -1;
    uint64_t back = (uint64_t)seconds * 60;
    for (int i = (int)snaps.size() - 1; i >= 0; i--)
        if (frame - snaps[i].frame >= back) return i;
    return 0;
}

void RewindHistory::makeThumb(const uint16_t* picture, std::vector<uint16_t>& out)
{
    // 2x2 average, per RGB565 channel
    out.resize((size_t)THUMB_W * THUMB_H);
    for (int y = 0; y < THUMB_H; y++) {
        const uint16_t* r0 = picture + (y * 2) * PICTURE_W;
        const uint16_t* r1 = r0 + PICTURE_W;
        uint16_t* d = &out[(size_t)y * THUMB_W];
        for (int x = 0; x < THUMB_W; x++) {
            uint16_t p[4] = { r0[x * 2], r0[x * 2 + 1], r1[x * 2], r1[x * 2 + 1] };
            int r = 0, g = 0, b = 0;
            for (int k = 0; k < 4; k++) {
                r += p[k] >> 11;
                g += (p[k] >> 5) & 63;
                b += p[k] & 31;
            }
            d[x] = (uint16_t)(((r / 4) << 11) | ((g / 4) << 5) | (b / 4));
        }
    }
}

bool RewindHistory::saveThumb(const std::string& path, const std::vector<uint16_t>& thumb)
{
    if (thumb.size() != (size_t)THUMB_W * THUMB_H) return false;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(thumb.data(), sizeof(uint16_t), thumb.size(), f) == thumb.size();
    return std::fclose(f) == 0 && ok;
}

bool RewindHistory::loadThumb(const std::string& path, std::vector<uint16_t>& thumb)
{
    thumb.clear();
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<uint16_t> t((size_t)THUMB_W * THUMB_H + 1);
    size_t n = std::fread(t.data(), sizeof(uint16_t), t.size(), f);
    std::fclose(f);
    if (n != (size_t)THUMB_W * THUMB_H) return false;   // not one of ours
    t.pop_back();
    thumb.swap(t);
    return true;
}
