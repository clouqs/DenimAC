#pragma once
#include "offsets.hpp" // unmodified copy from clouqs/assaultcube-1.3.0.2-offsets

// What an external reader needs on top of the offsets repository. Found by disassembling the same
// executable (SHA-256 5b588e6f...) and cross-checking the v1.3.0.2 source.
namespace ac1302 {
namespace rva {
inline constexpr std::uint32_t curpeer = 0x17F0D4;     // ENetPeer*, null unless connected to a server; read by multiplayer()
inline constexpr std::uint32_t totalmillis = 0x17F108; // int, real-time clock: advances every frame, even when paused
inline constexpr std::uint32_t keyms = 0x16F460;       // hashtable<int, keym>: size, numelems, table
}
namespace player {
inline constexpr std::uint32_t vtable_value = 0x54D0A4; // written at +0 by the constructor, 0x41C6B0
}

// Bytes of two functions that run every frame, so their pages are always resident. Both contain
// the absolute addresses used here, which makes them a stricter check than the PE header.
namespace build {
inline constexpr std::uint32_t image_base = 0x400000; // no ASLR in this executable
inline constexpr std::uint32_t multiplayer = 0x79C70;
inline constexpr std::uint8_t multiplayer_code[] = {
    0xA1, 0xD4, 0xF0, 0x57, 0x00, 0x56, 0x8B, 0xF1, 0x85, 0xC0, 0x74, 0x34, 0x85, 0xF6, 0x74, 0x2E};
inline constexpr std::uint32_t readmatrices = 0x570D0;
inline constexpr std::uint8_t readmatrices_code[] = {
    0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x83, 0xEC, 0x10, 0x68, 0x10, 0xE0, 0x57, 0x00, 0x68, 0xA6,
    0x0B, 0x00, 0x00, 0xFF, 0x15, 0x1C, 0x52, 0x52, 0x00, 0x68, 0xB0, 0xE0, 0x57, 0x00, 0x68, 0xA7,
    0x0B, 0x00, 0x00, 0xFF, 0x15, 0x1C, 0x52, 0x52, 0x00, 0xF3, 0x0F, 0x10, 0x05, 0x30, 0xE0, 0x57,
    0x00, 0xB9, 0xD0, 0xDF, 0x57, 0x00, 0xF3, 0x0F, 0x10, 0x0D, 0x20, 0xE0, 0x57, 0x00, 0xF3, 0x0F};
}

// guninfo from "reloadtime" to the end of the record.
struct GunTail {
    std::int16_t reloadtime, attackdelay, damage, piercing, projspeed, part, spread, recoil, magsize;
    std::int16_t kick_rot, kick_back, recoilincrease, recoilbase, maxrecoil, recoilbackfade, pushfactor;
    std::uint8_t isauto, padding;
};
static_assert(sizeof(GunTail) == 34);
inline constexpr std::uint32_t gun_stride = 104, gun_tail = 70;

// The table as stored in the executable. The game never writes it, so this is always the right
// value to restore, even if a previous session was interrupted with modifiers on.
inline constexpr GunTail stock_guns[9] = {
    {0, 500, 50, 100, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0},
    {1400, 160, 18, 0, 0, 0, 53, 10, 10, 6, 5, 6, 35, 58, 125, 1, 0, 0},
    {1800, 720, 60, 40, 0, 0, 10, 60, 10, 4, 4, 10, 60, 60, 150, 1, 0, 0},
    {2400, 880, 1, 0, 0, 0, 1, 35, 7, 9, 9, 10, 140, 140, 125, 1, 0, 0},
    {1650, 80, 16, 0, 0, 0, 45, 15, 30, 1, 2, 5, 25, 50, 188, 1, 1, 0},
    {1950, 1500, 82, 25, 0, 0, 50, 50, 5, 4, 4, 10, 85, 85, 100, 1, 0, 0},
    {2000, 120, 22, 0, 0, 0, 18, 30, 20, 0, 2, 3, 25, 50, 115, 1, 1, 0},
    {1000, 650, 200, 0, 20, 6, 1, 1, 1, 3, 1, 0, 0, 0, 0, 3, 0, 0},
    {1400, 80, 18, 0, 0, 0, 50, 10, 20, 6, 5, 4, 15, 25, 115, 1, 1, 0},
};
}
