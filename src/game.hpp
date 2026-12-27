#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "entity.hpp"
#include "memory.hpp"
#include "offsets_dma.hpp"

namespace ac {
inline constexpr int MaxPlayers = 256; // MAXCLIENTS in the game's protocol.h

enum class State : std::int32_t { NoDevice, NoGame, WrongBuild, ReadError, Online, Starting, Ready };
const char* Describe(State state);

// Keys as the game sees them. GetAsyncKeyState would read the keyboard of the DMA PC instead.
enum Key { MouseLeft, MouseRight, Mouse4, Mouse5, Alt, Shift, Space, KeyCount };

struct Player {
    std::uint32_t address;
    std::int32_t client, life, team, health, armour, gun, mag, ammo, frags, deaths, ping;
    Vec3 eye, vel;
    float yaw, pitch, eyeHeight, aboveEye, maxSpeed;
    std::uint8_t state;
    bool teammate;
    char name[34];

    bool Alive() const { return state == 0 && health > 0; }
    Vec3 Feet() const { return {eye.x, eye.y, eye.z - eyeHeight}; }
    Vec3 Top() const { return {eye.x, eye.y, eye.z + aboveEye}; }
};

// One coherent sample of the game. Plain data: it is also copied to the overlay process.
// While connected to a server only the fields needed to restore the modifiers are filled.
struct Snapshot {
    State state = State::NoDevice;
    std::int32_t gamemode = 0, width = 0, height = 0, gamespeed = 100, clock = 0;
    float matrix[16]{}, fovy = 0;
    bool matrixValid = false;
    bool keys[KeyCount]{};
    std::uint32_t selfAddress = 0;
    Entity self{};
    std::int32_t count = 0;
    Player players[MaxPlayers];

    bool Ready() const { return state == State::Ready; }
    std::size_t UsedBytes() const { return offsetof(Snapshot, players) + sizeof(Player) * count; }
};

bool TeamMode(int gamemode);
// Normalised position: (0,0) is the top left corner of the game image, (1,1) the bottom right one.
bool Project(const Snapshot& snapshot, const Vec3& point, Vec2& out, bool requireOnScreen = false);

enum class Build { Supported, Different, Unreadable };
Build CheckBuild(mem::Memory& memory, mem::Address base);

class GameReader {
public:
    GameReader(mem::Memory& memory, mem::Address base) : memory_(memory), base_(base) {}
    State Sample(Snapshot& out);

private:
    struct Globals { // 0x18ABF8
        std::int32_t gamemode;
        std::uint32_t unknown, player1, players;
        std::int32_t capacity, length;
    };
    struct Roster {
        std::uint32_t player1 = 0, players = 0;
        std::int32_t length = -1;
        std::array<std::uint32_t, MaxPlayers> slots{};
        std::vector<std::uint32_t> others;
    };
    struct KeyHeader { std::int32_t size, count; std::uint32_t table; };

    bool Current(const Globals& globals) const;
    bool ReloadRoster(const Globals& globals);
    void ResolveKeys(const KeyHeader& header);

    mem::Memory& memory_;
    mem::Address base_;
    Roster roster_;
    std::array<std::uint32_t, MaxPlayers> slots_{};
    std::vector<Entity> images_;
    std::array<std::uint32_t, KeyCount> keyAddress_{};
    KeyHeader keyHeader_{};
    std::vector<mem::Read> batch_;
};
} // namespace ac
