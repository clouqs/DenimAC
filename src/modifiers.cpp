#include "modifiers.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace ac {
namespace {
using namespace ac1302;
constexpr int EditingState = 4;   // CS_EDITING
constexpr std::uint32_t WeaponShots = weapon::shots;

bool AnyWeapon(const ModifierSettings& m) { return m.noRecoil || m.noReload || m.noSpread || m.fullAuto || m.rapidFire; }

GunTail Wanted(int gun, const ModifierSettings& m) {
    GunTail g = stock_guns[gun];
    if (m.noReload) g.reloadtime = 1;
    if (m.rapidFire) g.attackdelay = static_cast<std::int16_t>(std::clamp(m.rapidFireValue, 1, 1000));
    if (m.noSpread) g.spread = 0;
    if (m.noRecoil) g.recoil = g.kick_rot = g.kick_back = g.recoilbase = g.maxrecoil = 0; // recoilincrease is a divisor
    if (m.fullAuto) g.isauto = 1;
    return g;
}

// Compares the fields no modifier ever changes.
bool SameGun(const GunTail& a, const GunTail& b) {
    return a.damage == b.damage && a.piercing == b.piercing && a.projspeed == b.projspeed && a.part == b.part &&
        a.magsize == b.magsize && a.recoilbackfade == b.recoilbackfade && a.pushfactor == b.pushfactor;
}
} // namespace

void Modifiers::Guns(mem::Memory& memory, const ModifierSettings& m, double now, std::vector<mem::Write>& writes) {
    if (!AnyWeapon(m) && !gunsTouched_) return;
    const bool changed = m.noRecoil != lastGuns_.noRecoil || m.noReload != lastGuns_.noReload || m.noSpread != lastGuns_.noSpread ||
        m.fullAuto != lastGuns_.fullAuto || m.rapidFire != lastGuns_.rapidFire || m.rapidFireValue != lastGuns_.rapidFireValue;
    if (!changed && now < nextGuns_) return;
    std::array<GunTail, 9> current{};
    std::vector<mem::Read> batch;
    for (int i = 0; i < 9; ++i) mem::add(batch, base_ + rva::guns + i * gun_stride + gun_tail, current[i]);
    if (!memory.read(batch)) return;
    lastGuns_ = m;
    for (int i = 0; i < 9; ++i) if (!SameGun(current[i], stock_guns[i])) {
        gunsUnknown_ = true;
        gunsTouched_ = false;
        return;
    }
    gunsUnknown_ = false;
    bool same = true;
    for (int i = 0; i < 9; ++i) {
        const GunTail wanted = Wanted(i, m);
        if (std::memcmp(&current[i], &wanted, sizeof(wanted)) == 0) continue;
        mem::put(writes, base_ + rva::guns + i * gun_stride + gun_tail, wanted);
        same = false;
    }
    // Written values are read back on the next pass, so a lost write is repeated.
    gunsTouched_ = AnyWeapon(m) || !same;
    nextGuns_ = now + (same ? 0.25 : 0.02);
}

void Modifiers::Globals(mem::Memory& memory, const Snapshot& s, const ModifierSettings& m, double now, std::vector<mem::Write>& writes) {
    if ((m.fovOverride || fovSaved_) && now >= nextFov_) {
        float fov = 0;
        if (memory.get(base_ + rva::fov, fov) && std::isfinite(fov)) {
            if (m.fovOverride && !fovSaved_) { originalFov_ = fov; fovSaved_ = true; }
            const float wanted = m.fovOverride ? static_cast<float>(std::clamp(m.fovValue, 30, 150)) : originalFov_;
            if (fov != wanted) mem::put(writes, base_ + rva::fov, wanted);
            else if (!m.fovOverride) fovSaved_ = false;
            nextFov_ = now + 0.02;
        }
    }
    if (m.timeScale || speedSaved_) {
        if (m.timeScale && !speedSaved_) { originalSpeed_ = s.gamespeed; speedSaved_ = true; }
        const std::int32_t wanted = m.timeScale ? std::clamp(m.gameSpeed, 25, 300) : originalSpeed_;
        if (s.gamespeed != wanted) mem::put(writes, base_ + rva::gamespeed, wanted);
        else if (!m.timeScale) speedSaved_ = false;
    }
    // The game recomputes "roll" every frame just before drawing: clear its limits instead.
    if (m.noRoll || rollSaved_) {
        const float roll[2] = {s.self.maxroll, s.self.maxrolleffect};
        if (m.noRoll && !rollSaved_) { originalRoll_[0] = roll[0]; originalRoll_[1] = roll[1]; rollSaved_ = true; }
        const std::array<float, 2> wanted = {m.noRoll ? 0 : originalRoll_[0], m.noRoll ? 0 : originalRoll_[1]};
        if (roll[0] != wanted[0] || roll[1] != wanted[1]) mem::put(writes, s.selfAddress + player::maxroll, wanted);
        else if (!m.noRoll) rollSaved_ = false;
    }
}

void Modifiers::Update(mem::Memory& memory, const Snapshot& s, const ModifierSettings& m, Actions& actions, double now, std::vector<mem::Write>& writes) {
    const Entity& p = s.self;
    const mem::Address self = s.selfAddress;
    Guns(memory, m, now, writes);
    Globals(memory, s, m, now, writes);

    if (editing_ && (!m.noClip || p.lifesequence != editingLife_ || p.state != EditingState)) {
        // Written once, then confirmed by the next sample. Never touch a new life or another state.
        if (p.state == EditingState && p.lifesequence == editingLife_) mem::put(writes, self + player::state, std::uint8_t{0});
        else editing_ = false;
    }
    if (!s.Ready() || p.health <= 0 || (p.state != 0 && !(editing_ && p.state == EditingState))) {
        jumpSet_ = false;
        actions.Clear();
        return;
    }
    if (actions.heal.exchange(false) || m.godMode) {
        const std::array<std::int32_t, 2> wanted = {m.healthValue, m.armourValue};
        if (p.health != wanted[0] || p.armour != wanted[1]) mem::put(writes, self + player::health, wanted);
    }
    const int gun = p.gunselect;
    if (m.infiniteAmmo) for (int i = 1; i < 9; ++i) {
        // Topped up as soon as a shot is fired; two writes per weapon at most.
        const std::int32_t mag = std::max<std::int32_t>(1, stock_guns[i].magsize), ammo = 100;
        if (p.mag[i] != mag) mem::put(writes, self + player::mag + 4 * i, mag);
        if (p.ammo[i] != ammo) mem::put(writes, self + player::ammo + 4 * i, ammo);
    }
    if (m.rapidFire && p.gunwait[gun] > m.rapidFireValue) mem::put(writes, self + player::gunwait + 4 * gun, static_cast<std::int32_t>(m.rapidFireValue));
    // SMG and assault rifle ignore the table from the third shot on (dynspread): keep their burst
    // counter at -1, which the next shot brings to 0.
    if (m.noSpread && p.attacking && (gun == SUBGUN || gun == ASSAULT) && mem::pointer(p.weaponsel)) {
        std::int32_t shots = -1;
        if (memory.get(p.weaponsel + WeaponShots, shots) && shots >= 0 && shots < 1000)
            mem::put(writes, p.weaponsel + WeaponShots, std::int32_t{-1});
    }

    if (m.noClip && !editing_ && p.state == 0) {
        editing_ = true;
        editingLife_ = p.lifesequence;
        mem::put(writes, self + player::state, static_cast<std::uint8_t>(EditingState));
    }

    const bool space = s.keys[Space];
    // "jumpnext" stays set until landing, so the jump leaves on the very first frame on the ground
    // whatever the DMA latency. If the key is released in between, take it back.
    if (m.bunnyHop && !m.noClip && space && !p.crouching) {
        if (!p.jumpnext) mem::put(writes, self + player::jumpnext, std::uint8_t{1});
        jumpSet_ = true;
    } else if (jumpSet_) {
        if (p.jumpnext && !space) mem::put(writes, self + player::jumpnext, std::uint8_t{0});
        else jumpSet_ = false;
    }

    Vec3 velocity = p.vel;
    bool move = false, air = false;
    if (m.airJump && space && !previousSpace_ && !p.onfloor) { velocity.z = 2; move = air = true; }
    previousSpace_ = space;
    if (m.hover && !p.onfloor && !move) { velocity.z = 0; move = air = true; }
    if (m.speedHack || m.noClip) {
        // The game's own movement state follows the player's key bindings.
        const float forward = p.move, side = static_cast<float>(-p.strafe);
        const float length = std::sqrt(forward * forward + side * side);
        if (length > 0) {
            const float yaw = p.yaw * 0.01745329252f, scale = (m.noClip ? m.flySpeed : m.speedMultiplier) / length;
            velocity.x = (std::sin(yaw) * forward + std::cos(yaw) * side) * scale;
            velocity.y = (-std::cos(yaw) * forward + std::sin(yaw) * side) * scale;
            move = true;
        }
        if (m.noClip) {
            velocity.z = (space ? m.flySpeed : 0) - (p.trycrouch ? m.flySpeed : 0);
            move = true;
        }
    }
    if (actions.savePosition.exchange(false)) { bookmark_ = p.o; hasBookmark_ = true; }
    if (actions.teleport.exchange(false) && hasBookmark_) {
        const std::array<Vec3, 2> place = {bookmark_, Vec3{}}; // position and velocity are adjacent
        mem::put(writes, self + player::o, place);
        mem::put(writes, self + player::newpos, bookmark_);
        return;
    }
    if (move) mem::put(writes, self + player::vel, velocity);
    if (air) mem::put(writes, self + player::timeinair, std::int32_t{0});
}

bool Commit(mem::Memory& memory, mem::Address base, const Snapshot& s, const std::vector<mem::Write>& writes, bool restoring) {
    if (writes.empty()) return true;
    std::uint32_t curpeer = 1, player1 = 0, vtable = 0;
    std::vector<mem::Read> guard;
    mem::add(guard, base + rva::curpeer, curpeer);
    mem::add(guard, base + rva::player1, player1);
    mem::add(guard, s.selfAddress, vtable);
    if (!memory.read(guard) || player1 != s.selfAddress || vtable != player::vtable_value) return false;
    if (curpeer && !restoring) return false;
    bool ok = true;
    for (const auto& w : writes) ok = memory.write(w.address, w.data, w.size) && ok;
    return ok;
}
} // namespace ac
