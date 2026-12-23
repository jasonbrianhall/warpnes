#include "APU.hpp"
#include <cstring>

void SNESAPU::reset()
{
    memset(aram, 0, sizeof aram);
    memset(toSPC, 0, sizeof toSPC);
    memset(fromSPC, 0, sizeof fromSPC);
    fromSPC[0] = 0xAA; fromSPC[1] = 0xBB;   // IPL ROM "ready"
    booted = false;
    clock = 0;
}

uint8_t SNESAPU::cpuRead(int port)
{
    port &= 3;
    // Stand-in for the SPC700 until it exists: once the CPU has started
    // talking, answer each port with what it last wrote there
    return booted ? toSPC[port] : fromSPC[port];
}

void SNESAPU::cpuWrite(int port, uint8_t value)
{
    toSPC[port & 3] = value;
    booted = true;
}

void SNESAPU::mix(uint8_t* stream, int length)
{
    memset(stream, 0, length);   // signed 8-bit silence
}

void SNESAPU::serialize(StateIO& s)
{
    s.bytes(aram, sizeof aram);
    s.bytes(toSPC, sizeof toSPC);
    s.bytes(fromSPC, sizeof fromSPC);
    s.pod(booted);
}
