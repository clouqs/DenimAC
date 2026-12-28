// Runs the real reader, aim, modifiers and ESP on a fake 32-bit game. No DMA device, no game.
#include <windows.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include "esp.hpp"
#include "session.hpp"

using namespace ac;
namespace gun = ac1302;

static int passed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } ++passed; } while (0)

namespace {
constexpr std::uint32_t Base = 0x400000, Self = 0x1000000, First = 0x1001000, Second = 0x1002000, Third = 0x1003000;
constexpr std::uint32_t Roster = 0x2000000, KeyTable = 0x3000000, KeyNodes = 0x3002000, Weapon = 0x4000000;

struct Fake final : mem::Memory {
    std::map<std::uint32_t, std::array<std::uint8_t, 4096>> pages;
    int writes = 0;

    std::uint8_t* at(std::uint32_t address) {
        auto [page, created] = pages.try_emplace(address >> 12);
        if (created) page->second.fill(0);
        return page->second.data() + (address & 0xFFF);
    }
    void raw(std::uint32_t address, const void* data, std::uint32_t size) {
        for (std::uint32_t i = 0; i < size; ++i) *at(address + i) = static_cast<const std::uint8_t*>(data)[i];
    }
    template <typename T> void set(std::uint32_t address, const T& value) { raw(address, &value, sizeof(T)); }
    template <typename T> T value(std::uint32_t address) {
        T out{};
        for (std::uint32_t i = 0; i < sizeof(T); ++i) reinterpret_cast<std::uint8_t*>(&out)[i] = *at(address + i);
        return out;
    }
    bool read(std::vector<mem::Read>& items) override {
        bool complete = true;
        for (auto& item : items) {
            item.ok = true;
            for (std::uint32_t i = 0; i < item.size; ++i) {
                const auto page = pages.find((item.address + i) >> 12);
                if (page == pages.end()) { item.ok = false; break; }
                static_cast<std::uint8_t*>(item.out)[i] = page->second[(item.address + i) & 0xFFF];
            }
            if (!item.ok) {
                std::memset(item.out, 0, item.size);
                if (item.required) complete = false;
            }
        }
        return complete;
    }
    bool write(mem::Address address, const void* data, std::uint32_t size) override {
        ++writes;
        raw(address, data, size);
        return true;
    }
};

Entity Make(std::int32_t client, int health, Vec3 position) {
    Entity e{};
    e.vtable_physent = gun::player::vtable_value;
    e.o = position;
    e.health = health;
    e.clientnum = client;
    e.maxspeed = 16;
    e.eyeheight = 4.5f;
    e.aboveeye = 0.7f;
    e.gunselect = 6;
    e.maxroll = 4;
    e.maxrolleffect = 2;
    std::snprintf(e.name, sizeof(e.name), "\f3bot%d", client);
    return e;
}

struct World {
    Fake memory;
    Session session{memory, Base};
    Settings settings;
    Actions actions;
    double now = 100;
    std::int32_t clock = 1000;

    Entity get(std::uint32_t address) { return memory.value<Entity>(address); }
    void put(std::uint32_t address, const Entity& e) { memory.set(address, e); }
    void key(int index, bool down) { memory.set<std::uint8_t>(KeyNodes + index * 0x20 + 0x14, down); }

    World() {
        using namespace gun;
        memory.raw(Base + build::multiplayer, build::multiplayer_code, sizeof(build::multiplayer_code));
        memory.raw(Base + build::readmatrices, build::readmatrices_code, sizeof(build::readmatrices_code));
        memory.set<std::int32_t>(Base + rva::gamemode, 8);
        memory.set(Base + rva::player1, Self);
        memory.set(Base + rva::players_buf, Roster);
        memory.set<std::int32_t>(Base + rva::players_capacity, 256);
        memory.set<std::int32_t>(Base + rva::players_length, 3);
        memory.set(Roster, std::array<std::uint32_t, 3>{First, 0, Second});
        // Camera at the origin looking towards -y (yaw 0), z up.
        float model[16]{}, projection[16]{};
        model[0] = model[9] = model[6] = model[15] = 1;
        projection[0] = projection[5] = 1;
        projection[10] = projection[11] = -1;
        projection[14] = -0.2f;
        memory.set(Base + rva::mvmatrix, model);
        memory.set(Base + rva::projmatrix, projection);
        memory.set(Base + rva::fovy, 90.0f);
        memory.set<std::int32_t>(Base + rva::screenw, 800);
        memory.set<std::int32_t>(Base + rva::screenh, 600);
        memory.set<std::int32_t>(Base + rva::gamespeed, 100);
        memory.set<std::uint32_t>(Base + rva::curpeer, 0);
        memory.set(Base + rva::totalmillis, clock);
        memory.set(Base + rva::fov, 90.0f);
        for (int i = 0; i < 9; ++i) memory.set(Base + rva::guns + i * gun_stride + gun_tail, stock_guns[i]);

        memory.set(Base + rva::keyms, std::array<std::uint32_t, 3>{1024, KeyCount, KeyTable});
        for (int i = 0; i < 1024; ++i) memory.set<std::uint32_t>(KeyTable + 4 * i, 0);
        const std::int32_t codes[KeyCount] = {-1, -3, -8, -9, 0x400000E2, 0x400000E1, 32};
        for (int k = 0; k < KeyCount; ++k) {
            const std::uint32_t node = KeyNodes + k * 0x20;
            memory.set(node + 0x18, codes[k]);
            memory.set<std::uint32_t>(node + 0x1C, 0);
            memory.set<std::uint8_t>(node + 0x14, 0);
            memory.set(KeyTable + 4 * (static_cast<std::uint32_t>(codes[k]) & 1023), node);
        }
        // A second entry in front of SPACE's bucket: the chain has to be followed.
        const std::uint32_t other = KeyNodes + 0x400;
        memory.set<std::int32_t>(other + 0x18, 32 + 1024);
        memory.set(other + 0x1C, KeyNodes + Space * 0x20);
        memory.set(KeyTable + 4 * 32, other);

        put(Self, Make(1, 100, {0, 0, 0}));
        put(First, Make(2, 80, {0, -20, 0}));
        put(Second, Make(3, 10, {4, -30, 0}));
        memory.set<std::int32_t>(Weapon + gun::weapon::shots, 5);
    }

    State tick(double step = 0.01) {
        now += step;
        clock += 10;
        memory.set(Base + gun::rva::totalmillis, clock);
        return session.Tick(settings, actions, now);
    }
    void run(int count) { while (count--) tick(); }
};

int ReaderChecks() {
    World w;
    CHECK(CheckBuild(w.memory, Base) == Build::Supported);
    Fake empty;
    CHECK(CheckBuild(empty, Base) == Build::Unreadable);
    CHECK(w.tick() == State::Ready);
    const Snapshot& s = w.session.View();
    CHECK(s.count == 2 && s.players[0].address == First && s.players[1].address == Second);
    CHECK(std::string(s.players[0].name) == "bot2" && s.matrixValid && s.width == 800 && s.height == 600);
    Vec2 at;
    CHECK(Project(s, {0, -20, 0}, at, true) && std::fabs(at.x - 0.5f) < 1e-4f && std::fabs(at.y - 0.5f) < 1e-4f);
    CHECK(Project(s, {0, -20, 10}, at, true) && at.y < 0.5f);
    CHECK(!Project(s, {0, 20, 0}, at));

    // Team modes mark teammates, free-for-all does not.
    Entity first = w.get(First);
    first.team = 0;
    w.put(First, first);
    w.tick();
    CHECK(!w.session.View().players[0].teammate);
    w.memory.set<std::int32_t>(Base + gun::rva::gamemode, 7);
    w.tick();
    CHECK(w.session.View().players[0].teammate);

    // Sparse vector with a high client number, then a respawn that moves player1.
    w.memory.set(Roster, std::array<std::uint32_t, 3>{0, 0, 0});
    w.memory.set(Roster + 4 * 255, First);
    w.memory.set<std::int32_t>(Base + gun::rva::players_length, 256);
    CHECK(w.tick() == State::Ready && w.session.View().count == 1 && w.session.View().players[0].address == First);
    w.put(Third, Make(1, 55, {0, 0, 0}));
    w.memory.set(Base + gun::rva::player1, Third);
    CHECK(w.tick() == State::Ready && w.session.View().selfAddress == Third && w.session.View().self.health == 55);

    // Keys come from the game's table, including the chained entry.
    w.key(Space, true);
    w.key(MouseRight, true);
    w.tick();
    CHECK(w.session.View().keys[Space] && w.session.View().keys[MouseRight] && !w.session.View().keys[MouseLeft]);
    w.memory.set<std::int32_t>(Base + gun::rva::players_length, 1000);
    CHECK(w.tick() == State::Starting);
    return 0;
}

int SafetyChecks() {
    World w;
    w.settings.aim.enabled = true;
    w.settings.aim.aimKey = false;
    w.settings.modifiers.godMode = w.settings.modifiers.noRecoil = w.settings.modifiers.infiniteAmmo = true;
    w.settings.modifiers.healthValue = 999;
    w.run(20);
    CHECK(w.memory.writes == 0); // read-only until allowed

    // Connected to a remote server: players, aim and writes work like in a local match.
    w.settings.dma.allowWrites = true;
    w.memory.set<std::uint32_t>(Base + gun::rva::curpeer, 0x5000000);
    for (int i = 0; i < 20; ++i) CHECK(w.tick() == State::Ready);
    CHECK(w.memory.writes > 0 && w.session.View().count == 2 && w.session.View().matrixValid);
    CHECK(w.session.Target().address == First);

    // A game that stopped advancing (exited, pages still cached) gets no more writes.
    w.run(5);
    CHECK(w.memory.writes > 0);
    Entity self = w.get(Self);
    self.health = 3;
    w.put(Self, self);
    const int before = w.memory.writes;
    w.now += 1;
    w.session.Tick(w.settings, w.actions, w.now);
    CHECK(w.memory.writes == before);
    CHECK(!w.session.Stalled(w.now) && w.session.Stalled(w.now + 4));

    // The guard re-reads the anchors: a snapshot of a player that is gone is refused.
    w.tick();
    Snapshot old = w.session.View();
    std::vector<mem::Write> writes;
    mem::put(writes, Self + gun::player::health, std::int32_t{1});
    CHECK(Commit(w.memory, Base, old, writes));
    w.memory.set(Base + gun::rva::player1, Third);
    CHECK(!Commit(w.memory, Base, old, writes));
    w.memory.set(Base + gun::rva::player1, Self);
    w.memory.set<std::uint32_t>(Self, 0x1234);
    CHECK(!Commit(w.memory, Base, old, writes));
    w.memory.set(Self, gun::player::vtable_value);
    // Still connected to the server above: the writes are not held back.
    CHECK(Commit(w.memory, Base, old, writes));
    return 0;
}

int AimChecks() {
    World w;
    auto& a = w.settings.aim;
    a.enabled = true; a.aimKey = false; a.screenCheck = false; a.smoothAim = false;
    a.stickyTarget = false; a.switchDelayMs = 0; a.fov = 180;
    w.settings.dma.allowWrites = true;
    Entity self = w.get(Self);
    self.yaw = 350; // First is 10 degrees away, Second about 18
    w.put(Self, self);
    w.tick();
    CHECK(w.session.Target().address == First && std::fabs(std::remainder(w.get(Self).yaw, 360.0f)) < 0.01f);
    a.priority = AimSettings::LowestHealth; w.tick(); CHECK(w.session.Target().address == Second);
    a.priority = AimSettings::ClosestDistance; w.tick(); CHECK(w.session.Target().address == First);
    Entity first = w.get(First);
    first.state = 1; w.put(First, first); w.tick(); CHECK(w.session.Target().address == Second);
    first.state = 0; w.put(First, first);
    a.maxDistance = 1; w.tick(); CHECK(w.session.Target().address == 0); a.maxDistance = 300;
    self = w.get(Self); self.yaw = 180; w.put(Self, self);
    a.fov = 1; w.tick(); CHECK(w.session.Target().address == 0);
    a.fov = 180; a.priority = AimSettings::ClosestToCrosshair; a.smoothAim = true;
    self.yaw = 90; w.put(Self, self); w.tick();
    CHECK(w.get(Self).yaw < 90 && w.get(Self).yaw > 80);
    CHECK(w.get(Self).maxspeed == 16);

    // Smoothing wraps the short way round 360.
    self = w.get(Self); self.yaw = 359; w.put(Self, self); w.tick();
    CHECK(w.get(Self).yaw > 359 || w.get(Self).yaw < 0.01f);

    Player p{};
    p.eye = {0, -20, 0}; p.vel = {1, 0, 0}; p.maxSpeed = 16;
    AimSettings lead; lead.prediction = true; lead.leadSeconds = 0.1f;
    CHECK(std::fabs(AimPoint(lead, p).x - 1.6f) < 0.001f);

    // Aim key read from the game.
    a.aimKey = true; w.tick(); CHECK(w.session.Target().address == 0);
    w.key(MouseRight, true); w.tick(); CHECK(w.session.Target().address == First);
    w.key(MouseRight, false); a.aimKey = false;

    // Acquisition delay.
    a.switchDelayMs = 500; a.enabled = false; w.tick(); a.enabled = true;
    self = w.get(Self); self.yaw = 40; w.put(Self, self);
    w.run(10); CHECK(w.get(Self).yaw == 40);
    w.tick(0.2); w.tick(0.2); w.tick(0.2); CHECK(w.get(Self).yaw != 40);
    a.switchDelayMs = 0;

    // Automatic fire presses, then releases when the aim is switched off.
    a.autoFire = true; a.smoothAim = false;
    self = w.get(Self); self.mag[6] = 20; w.put(Self, self);
    w.run(2); CHECK(w.get(Self).attacking == 1);
    a.enabled = false; w.run(2); CHECK(w.get(Self).attacking == 0);
    return 0;
}

std::int16_t Spread(World& w, int i) {
    return w.memory.value<gun::GunTail>(Base + gun::rva::guns + i * gun::gun_stride + gun::gun_tail).spread;
}

int ModifierChecks() {
    World w;
    auto& m = w.settings.modifiers;
    w.settings.dma.allowWrites = true;
    w.run(3);
    CHECK(w.memory.writes == 0 && !w.session.NeedsRestore());

    m.noRecoil = m.noSpread = m.fullAuto = m.noReload = true;
    w.run(5);
    const auto tail = [&](int i) { return w.memory.value<gun::GunTail>(Base + gun::rva::guns + i * gun::gun_stride + gun::gun_tail); };
    CHECK(tail(6).recoil == 0 && tail(6).spread == 0 && tail(6).isauto == 1 && tail(6).reloadtime == 1);
    CHECK(tail(6).recoilincrease == gun::stock_guns[6].recoilincrease);
    int before = w.memory.writes;
    w.run(100);
    CHECK(w.memory.writes == before); // nothing rewritten while the values stay
    m.noRecoil = m.noSpread = m.fullAuto = m.noReload = false;
    w.run(100);
    for (int i = 0; i < 9; ++i) CHECK(std::memcmp(&gun::stock_guns[i], &w.memory.at(Base + gun::rva::guns + i * gun::gun_stride + gun::gun_tail)[0], sizeof(gun::GunTail)) == 0);
    CHECK(!w.session.NeedsRestore());

    m.fovOverride = true; m.fovValue = 120; w.run(5);
    CHECK(w.memory.value<float>(Base + gun::rva::fov) == 120);
    m.timeScale = true; m.gameSpeed = 50; m.noRoll = true; w.run(5);
    CHECK(w.memory.value<std::int32_t>(Base + gun::rva::gamespeed) == 50 && w.get(Self).maxroll == 0);
    m.fovOverride = m.timeScale = m.noRoll = false; w.run(10);
    CHECK(w.memory.value<float>(Base + gun::rva::fov) == 90 && w.memory.value<std::int32_t>(Base + gun::rva::gamespeed) == 100);
    CHECK(w.get(Self).maxroll == 4 && w.get(Self).maxrolleffect == 2);

    m.infiniteAmmo = true; w.run(2);
    CHECK(w.get(Self).mag[6] == gun::stock_guns[6].magsize && w.get(Self).ammo[6] == 100);
    m.infiniteAmmo = false;
    Entity self = w.get(Self);
    self.gunwait[6] = 600; self.gunwait[7] = 777; w.put(Self, self);
    m.rapidFire = true; m.rapidFireValue = 10; w.run(3);
    CHECK(w.get(Self).gunwait[6] == 10 && w.get(Self).gunwait[7] == 777);
    m.rapidFire = false;

    self = w.get(Self); self.attacking = 1; self.weaponsel = Weapon; w.put(Self, self);
    m.noSpread = true; w.run(2);
    CHECK(w.memory.value<std::int32_t>(Weapon + gun::weapon::shots) == -1 && Spread(w, 4) == 0);
    m.noSpread = false; self.attacking = 0; w.put(Self, self); w.run(50);
    CHECK(Spread(w, 4) == gun::stock_guns[4].spread);

    m.noClip = true; w.run(2); CHECK(w.get(Self).state == 4);
    m.noClip = false; w.run(2); CHECK(w.get(Self).state == 0);

    m.bunnyHop = true; w.key(Space, true); w.run(2); CHECK(w.get(Self).jumpnext == 1);
    w.key(Space, false); w.run(2); CHECK(w.get(Self).jumpnext == 0);
    m.bunnyHop = false;

    self = w.get(Self); self.move = 1; w.put(Self, self);
    m.speedHack = true; m.speedMultiplier = 3; w.run(2);
    CHECK(std::fabs(w.get(Self).vel.y + 3) < 0.001f && std::fabs(w.get(Self).vel.x) < 0.001f);
    m.speedHack = false;

    w.actions.savePosition = true; w.run(1);
    self = w.get(Self); self.o = {10, 10, 10}; w.put(Self, self);
    w.actions.teleport = true; w.run(1);
    CHECK(w.get(Self).o.x == 0 && w.get(Self).newpos.x == 0 && w.session.Stats().bookmark);

    // Switching the writes off restores whatever was changed.
    m.noSpread = true; m.fovOverride = true; w.run(5);
    w.settings.dma.allowWrites = false; w.run(20);
    CHECK(Spread(w, 4) == gun::stock_guns[4].spread && w.memory.value<float>(Base + gun::rva::fov) == 90);
    CHECK(!w.session.NeedsRestore());
    before = w.memory.writes;
    w.run(20);
    CHECK(w.memory.writes == before);

    // An unknown gun table is left alone.
    World other;
    other.settings.dma.allowWrites = true;
    other.settings.modifiers.noSpread = true;
    other.memory.set<std::int16_t>(Base + gun::rva::guns + gun::gun_tail + 4, 999);
    other.run(10);
    CHECK(other.memory.writes == 0 && other.session.Stats().gunsUnknown);
    return 0;
}

int EspChecks() {
    World w;
    w.settings.esp.showTeam = true;
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(800, 600);
    io.DeltaTime = 1.0f / 60;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    w.memory.set<std::int32_t>(Base + gun::rva::players_length, 1);
    Entity first = w.get(First);
    first.o = {0, -10, 0};
    first.eyeheight = 1;
    first.aboveeye = 0.2f;
    w.put(First, first);
    const auto draw = [&] {
        w.tick();
        ImGui::NewFrame();
        const EspCounts counts = DrawEsp(ImGui::GetBackgroundDrawList(), ImVec2(0, 0), io.DisplaySize, w.session.View(),
                                         w.settings.esp, w.settings.aim, w.session.Target());
        ImGui::Render();
        return counts;
    };
    CHECK(draw().drawn == 1);
    first.o.z = 10; w.put(First, first); // head outside the screen, lower body inside
    CHECK(draw().drawn == 1);
    first.o.z = 40; w.put(First, first);
    CHECK(draw().drawn == 0);
    first.o = {0, 10, 0}; w.put(First, first); w.settings.esp.offscreen = w.settings.esp.radar = true;
    const EspCounts behind = draw();
    CHECK(behind.alive == 1 && behind.drawn == 0);
    ImGui::DestroyContext();
    return 0;
}

int ProfileChecks() {
    wchar_t folder[MAX_PATH], file[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    GetTempFileNameW(folder, L"acd", 0, file);
    Settings saved, loaded;
    saved.aim.fov = 42; saved.aim.priority = AimSettings::LowestHealth; saved.esp.enemyColor[1] = 0.5f;
    saved.modifiers.gameSpeed = 150; saved.modifiers.godMode = true; saved.dma.allowWrites = true; saved.dma.readRate = 250;
    SaveProfile(file, saved);
    const bool found = LoadProfile(file, loaded);
    DeleteFileW(file);
    CHECK(found && loaded.aim.fov == 42 && loaded.aim.priority == AimSettings::LowestHealth && loaded.esp.enemyColor[1] == 0.5f);
    CHECK(loaded.modifiers.gameSpeed == 150 && loaded.dma.readRate == 250);
    CHECK(!loaded.modifiers.godMode && !loaded.dma.allowWrites);
    return 0;
}
} // namespace

int main() {
    if (ReaderChecks() || SafetyChecks() || AimChecks() || ModifierChecks() || EspChecks() || ProfileChecks()) return 1;
    std::printf("PASS: %d checks (synthetic game memory)\n", passed);
    return 0;
}
