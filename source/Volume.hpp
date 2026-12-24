#ifndef VOLUME_HPP
#define VOLUME_HPP

// Volume control of the front ends (apart from the system's): scales the
// 8-bit signed samples (AUDIO_S8) the emulator hands the audio callback,
// or the SNES core's 16-bit ones (AUDIO_S16SYS).
// percent 0-100; it is squared so the 10 % steps sound even.

#include <cstdint>

inline int volumeGain(int percent, bool muted)   // 0-256
{
    if (muted || percent <= 0) return 0;
    if (percent >= 100) return 256;
    return percent * percent * 256 / 10000;
}

inline void applyVolumeS8(uint8_t* buffer, int len, int gain)
{
    if (gain >= 256) return;
    for (int i = 0; i < len; i++)
        buffer[i] = (uint8_t)(int8_t)(((int8_t)buffer[i] * gain) / 256);
}

inline void applyVolumeS16(uint8_t* buffer, int len, int gain)
{
    if (gain >= 256) return;
    int16_t* s = (int16_t*)buffer;
    for (int i = 0; i < len / 2; i++)
        s[i] = (int16_t)((s[i] * gain) / 256);
}

#endif
