#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ac {
namespace {
using namespace ac1302;

struct View { // 0x17E010
    float modelview[16];
    std::uint8_t gap[0x50]; // far plane, inverse modelview
    float aspect, fovy;
    std::uint32_t camera1, pad;
    float projection[16];
};
static_assert(offsetof(View, fovy) == rva::fovy - rva::mvmatrix);
static_assert(offsetof(View, projection) == rva::projmatrix - rva::mvmatrix);

struct Screen { // 0x191ED8
    std::int32_t width, height;
    std::uint8_t gap[0x58];
    std::int32_t gamespeed;
};
static_assert(offsetof(Screen, gamespeed) == rva::gamespeed - rva::screenw);

struct Session { // 0x17F0D4
    std::uint32_t curpeer;
    std::uint8_t gap[0x30];
    std::int32_t totalmillis;
};
static_assert(offsetof(Session, totalmillis) == rva::totalmillis - rva::curpeer);

struct KeyNode { // hashtable<int, keym>::chain
    std::int32_t code;
    std::uint32_t name, actions[3];
    std::uint8_t pressed, defaults[3];
    std::int32_t key;
    std::uint32_t next;
};
static_assert(sizeof(KeyNode) == 0x20);

// SDL key codes, in the order of ac::Key. Mouse buttons are negative (keymap.cfg).
constexpr std::int32_t KeyCodes[KeyCount] = {-1, -3, -8, -9, 0x400000E2, 0x400000E1, 32};

// 0x400 bytes starting at the position: up to the head included, and still a short read.
constexpr std::uint32_t EntityStart = offsetof(Entity, o), EntityBytes = 0x400;
mem::Read EntityRead(std::uint32_t address, Entity& image) {
    return {address + EntityStart, reinterpret_cast<std::uint8_t*>(&image) + EntityStart, EntityBytes, false, false};
}

bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

bool Plausible(const Entity& e) {
    // Maps are at most 2048 cubes wide; anything outside is a slot freed or reused during the read.
    return Finite(e.o) && Finite(e.vel) && std::fabs(e.o.x) < 4096 && std::fabs(e.o.y) < 4096 && std::fabs(e.o.z) < 4096 &&
        std::isfinite(e.yaw) && std::isfinite(e.pitch) && e.state <= 5 && e.type <= 1 &&
        e.gunselect >= 0 && e.gunselect < 9 && e.health > -100000 && e.health < 100000 &&
        e.eyeheight > 0 && e.eyeheight < 20 && e.aboveeye >= 0 && e.aboveeye < 20;
}

// The matrix is read while the game may be writing it: reject a view that is not a rotation.
bool Combine(const View& view, float (&out)[16]) {
    const float* m = view.modelview;
    const float* p = view.projection;
    for (int i = 0; i < 16; ++i) if (!std::isfinite(m[i]) || !std::isfinite(p[i])) return false;
    for (int a = 0; a < 3; ++a) for (int b = a; b < 3; ++b) {
        const float dot = m[a] * m[b] + m[4 + a] * m[4 + b] + m[8 + a] * m[8 + b];
        if (std::fabs(dot - (a == b ? 1.0f : 0.0f)) > 0.02f) return false;
    }
    if (p[0] == 0 || p[5] == 0) return false;
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) {
        float sum = 0;
        for (int k = 0; k < 4; ++k) sum += p[k * 4 + r] * m[c * 4 + k];
        out[c * 4 + r] = sum;
    }
    return true;
}

void CopyName(char (&out)[34], const char (&name)[260]) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < sizeof(name) && name[i] && n + 1 < sizeof(out); ++i) {
        if (name[i] == '\f') { ++i; continue; } // colour code: \f followed by one character
        if (name[i] >= 32 && name[i] < 127) out[n++] = name[i];
    }
    out[n] = 0;
}

Player MakePlayer(std::uint32_t address, const Entity& e, bool teammate) {
    Player p{};
    p.address = address;
    p.client = e.clientnum; p.life = e.lifesequence; p.team = e.team;
    p.health = e.health; p.armour = e.armour;
    p.gun = e.gunselect; p.mag = e.mag[e.gunselect]; p.ammo = e.ammo[e.gunselect];
    p.frags = e.frags; p.deaths = e.deaths; p.ping = e.ping;
    p.eye = e.o; p.vel = e.vel;
    p.yaw = e.yaw; p.pitch = e.pitch;
    p.eyeHeight = e.eyeheight; p.aboveEye = e.aboveeye; p.maxSpeed = e.maxspeed;
    p.state = e.state; p.teammate = teammate;
    CopyName(p.name, e.name);
    return p;
}
} // namespace

const char* Describe(State state) {
    switch (state) {
    case State::NoDevice: return "Waiting for the DMA device";
    case State::NoGame: return "DMA connected - start AssaultCube on the gaming PC";
    case State::WrongBuild: return "Unsupported ac_client.exe (1.3.0.2 x86 required)";
    case State::ReadError: return "Read error";
    case State::Online: return "Connected to a remote server: disabled, local matches only";
    case State::Starting: return "Game starting";
    case State::Ready: return "Local match";
    }
    return "";
}

bool TeamMode(int mode) {
    return mode == 0 || mode == 4 || mode == 5 || mode == 7 || mode == 11 || mode == 13 ||
        mode == 14 || mode == 16 || mode == 17 || mode == 20 || mode == 21;
}

bool Project(const Snapshot& s, const Vec3& p, Vec2& out, bool requireOnScreen) {
    if (!s.matrixValid) return false;
    const float* m = s.matrix;
    const float w = p.x * m[3] + p.y * m[7] + p.z * m[11] + m[15];
    if (!std::isfinite(w) || w <= 0.01f) return false;
    const float x = (p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12]) / w;
    const float y = (p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13]) / w;
    out = {(x + 1) * 0.5f, (1 - y) * 0.5f};
    return std::isfinite(x) && std::isfinite(y) && (!requireOnScreen || (std::fabs(x) <= 1 && std::fabs(y) <= 1));
}

Build CheckBuild(mem::Memory& memory, mem::Address base) {
    std::array<std::uint8_t, sizeof(build::multiplayer_code)> multiplayer{};
    std::array<std::uint8_t, sizeof(build::readmatrices_code)> readmatrices{};
    std::vector<mem::Read> batch;
    mem::add(batch, base + build::multiplayer, multiplayer);
    mem::add(batch, base + build::readmatrices, readmatrices);
    if (!memory.read(batch)) return Build::Unreadable;
    const bool same = std::memcmp(multiplayer.data(), build::multiplayer_code, multiplayer.size()) == 0 &&
        std::memcmp(readmatrices.data(), build::readmatrices_code, readmatrices.size()) == 0;
    // The code embeds absolute addresses, so it only matches at the image base it was linked for.
    return same && base == build::image_base ? Build::Supported : Build::Different;
}

bool GameReader::Current(const Globals& g) const {
    return g.player1 == roster_.player1 && g.players == roster_.players && g.length == roster_.length &&
        (g.length == 0 || std::memcmp(slots_.data(), roster_.slots.data(), g.length * sizeof(slots_[0])) == 0);
}

bool GameReader::ReloadRoster(const Globals& g) {
    roster_ = {};
    if (!mem::pointer(g.player1)) return false;
    if (g.length < 0 || g.length > MaxPlayers || g.capacity < g.length || (g.length && !mem::pointer(g.players))) return false;
    if (g.length) {
        std::vector<mem::Read> table{{g.players, roster_.slots.data(), static_cast<std::uint32_t>(g.length * sizeof(slots_[0]))}};
        if (!memory_.read(table)) return false;
    }
    roster_.player1 = g.player1;
    roster_.players = g.players;
    roster_.length = g.length;
    for (int i = 0; i < g.length; ++i) {
        const auto address = roster_.slots[i];
        if (mem::pointer(address) && address != g.player1 &&
            std::find(roster_.others.begin(), roster_.others.end(), address) == roster_.others.end())
            roster_.others.push_back(address);
    }
    images_.resize(roster_.others.size());
    return true;
}

// The game keeps a "pressed" flag for each key in a hash table. The nodes never move once created,
// so their addresses are looked up again only when the table grows.
void GameReader::ResolveKeys(const KeyHeader& header) {
    keyHeader_ = header;
    keyAddress_ = {};
    if (header.size <= 0 || header.size > 4096 || (header.size & (header.size - 1)) || !mem::pointer(header.table)) return;
    std::array<std::uint32_t, KeyCount> node{};
    std::vector<mem::Read> batch;
    for (int k = 0; k < KeyCount; ++k)
        mem::add(batch, header.table + 4 * (static_cast<std::uint32_t>(KeyCodes[k]) & (header.size - 1)), node[k], false);
    memory_.read(batch);
    for (int depth = 0; depth < 32; ++depth) {
        std::array<KeyNode, KeyCount> data{};
        batch.clear();
        for (int k = 0; k < KeyCount; ++k)
            if (!keyAddress_[k] && mem::pointer(node[k])) mem::add(batch, node[k], data[k], false);
        if (batch.empty()) break;
        memory_.read(batch);
        for (int k = 0; k < KeyCount; ++k) {
            if (keyAddress_[k] || !mem::pointer(node[k])) continue;
            if (data[k].key == KeyCodes[k]) keyAddress_[k] = node[k] + offsetof(KeyNode, pressed);
            node[k] = data[k].next;
        }
    }
}

State GameReader::Sample(Snapshot& out) {
    out.count = 0;
    for (int attempt = 0; attempt < 4; ++attempt) {
        // Everything goes in a single transaction, using the pointers of the previous sample.
        // The pointers are read again in the same transaction: if they changed, start over.
        Globals globals{};
        View view{};
        Screen screen{};
        Session session{};
        KeyHeader keyHeader{};
        std::array<std::uint8_t, KeyCount> pressed{};
        batch_.clear();
        mem::add(batch_, base_ + rva::gamemode, globals);
        mem::add(batch_, base_ + rva::mvmatrix, view);
        mem::add(batch_, base_ + rva::screenw, screen);
        mem::add(batch_, base_ + rva::curpeer, session);
        mem::add(batch_, base_ + rva::keyms, keyHeader);
        const std::size_t selfItem = batch_.size();
        if (roster_.player1) {
            if (roster_.length > 0)
                batch_.push_back({roster_.players, slots_.data(), static_cast<std::uint32_t>(roster_.length * sizeof(slots_[0])), false, false});
            batch_.push_back(EntityRead(roster_.player1, out.self));
            for (std::size_t i = 0; i < images_.size(); ++i) batch_.push_back(EntityRead(roster_.others[i], images_[i]));
            for (int k = 0; k < KeyCount; ++k) if (keyAddress_[k]) mem::add(batch_, keyAddress_[k], pressed[k], false);
        }
        if (!memory_.read(batch_)) return out.state = State::ReadError;
        if (!Current(globals)) {
            if (!ReloadRoster(globals)) return out.state = State::Starting;
            continue;
        }
        if (std::memcmp(&keyHeader, &keyHeader_, sizeof(keyHeader)) != 0) {
            ResolveKeys(keyHeader);
            continue;
        }

        const std::size_t self = selfItem + (roster_.length > 0 ? 1 : 0);
        if (!batch_[self].ok || !Plausible(out.self)) return out.state = State::Starting;
        out.selfAddress = roster_.player1;
        out.gamemode = globals.gamemode;
        out.width = screen.width;
        out.height = screen.height;
        out.gamespeed = screen.gamespeed;
        out.clock = session.totalmillis;
        for (int k = 0; k < KeyCount; ++k) out.keys[k] = pressed[k] == 1;
        // Other people's matches stay out: nothing about the players leaves this function.
        if (session.curpeer) {
            out.matrixValid = false;
            return out.state = State::Online;
        }
        // A torn matrix lasts one sample: keep the previous one for that sample.
        float matrix[16];
        if (Combine(view, matrix) && std::isfinite(view.fovy)) {
            std::memcpy(out.matrix, matrix, sizeof(matrix));
            out.fovy = view.fovy;
            out.matrixValid = screen.width > 0 && screen.height > 0;
        }
        const bool teams = TeamMode(globals.gamemode);
        for (std::size_t i = 0; i < images_.size(); ++i) {
            const Entity& e = images_[i];
            if (!batch_[self + 1 + i].ok || !Plausible(e)) continue;
            const bool teammate = teams && e.team >= 0 && e.team <= 1 && e.team == out.self.team;
            out.players[out.count++] = MakePlayer(roster_.others[i], e, teammate);
        }
        return out.state = State::Ready;
    }
    return out.state = State::Starting;
}
} // namespace ac
