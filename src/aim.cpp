#include "aim.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace ac {
namespace {
constexpr float Degrees = 57.295779513f;
float Wrap(float v) { return std::remainder(v, 360.0f); }

void Angles(const Vec3& from, const Vec3& to, float& yaw, float& pitch) {
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    yaw = std::atan2(y, x) * Degrees + 90.0f;
    pitch = std::atan2(z, std::sqrt(x * x + y * y)) * Degrees;
}

int AimKey(int virtualKey) {
    switch (virtualKey) {
    case 0x01: return MouseLeft;
    case 0x05: return Mouse4;
    case 0x06: return Mouse5;
    case 0x12: return Alt;
    case 0x10: return Shift;
    default: return MouseRight;
    }
}

bool Candidate(const Snapshot& s, const AimSettings& a, const Player& p, float& angle, float& distance) {
    if (!p.Alive() || (a.teamCheck && p.teammate)) return false;
    const float dx = p.eye.x - s.self.o.x, dy = p.eye.y - s.self.o.y, dz = p.eye.z - s.self.o.z;
    distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(distance) || distance > a.maxDistance) return false;
    const Vec3 point = AimPoint(a, p);
    Vec2 screen;
    if (a.screenCheck && !Project(s, point, screen, true)) return false;
    float yaw, pitch;
    Angles(s.self.o, point, yaw, pitch);
    angle = std::hypot(Wrap(yaw - s.self.yaw), pitch - s.self.pitch);
    return std::isfinite(angle) && angle <= a.fov;
}
} // namespace

Vec3 AimPoint(const AimSettings& a, const Player& player) {
    Vec3 p = player.eye;
    if (a.targetBone == AimSettings::Neck) p.z -= 0.4f;
    if (a.targetBone == AimSettings::Chest) p.z -= player.eyeHeight * 0.45f;
    if (a.prediction) {
        const float t = std::clamp(a.leadSeconds, 0.0f, 0.3f) * player.maxSpeed;
        p.x += player.vel.x * t;
        p.y += player.vel.y * t;
        p.z += player.vel.z * t;
    }
    return p;
}

// The game clears "attacking" after each shot of a semi-automatic weapon, so it has to be set again.
int Aim::Trigger(const Snapshot& s, bool fire) {
    if (fire) {
        ownsTrigger_ = true;
        triggerLife_ = s.self.lifesequence;
        return s.self.attacking ? -1 : 1;
    }
    // Keep releasing until a sample confirms it: a lost write would leave the weapon firing.
    if (ownsTrigger_ && s.self.attacking && s.self.lifesequence == triggerLife_ && !s.keys[MouseLeft]) return 0;
    ownsTrigger_ = false;
    return -1;
}

Aim::Result Aim::Update(const Snapshot& s, const AimSettings& a, double now, bool apply) {
    Result result;
    const float dt = last_ < 0 ? 1.0f / 60 : static_cast<float>(std::clamp(now - last_, 0.0, 0.05));
    last_ = now;
    const bool firing = s.self.attacking || s.keys[MouseLeft];
    if (!a.enabled || !s.Ready() || !s.self.Alive() || (a.aimKey && !s.keys[AimKey(a.aimKeyCode)]) ||
        (a.onlyFiring && !firing) || (a.scopedOnly && !s.self.scoping)) {
        target_ = {};
        result.trigger = Trigger(s, false);
        return result;
    }

    float angle = 0, distance = 0;
    const Player* best = nullptr;
    bool kept = false;
    for (int i = 0; i < s.count; ++i) {
        const Player& p = s.players[i];
        if (p.address != target_.address) continue;
        kept = p.client == client_ && p.life == life_ && Candidate(s, a, p, angle, distance);
        if (kept && a.stickyTarget) best = &p;
        break;
    }
    if (!best) {
        float score = std::numeric_limits<float>::max();
        for (int i = 0; i < s.count; ++i) {
            const Player& p = s.players[i];
            if (!Candidate(s, a, p, angle, distance)) continue;
            const float value = a.priority == AimSettings::ClosestDistance ? distance :
                a.priority == AimSettings::LowestHealth ? static_cast<float>(p.health) : angle;
            if (value < score) { score = value; best = &p; }
        }
    }
    if (!best) {
        target_ = {};
        result.trigger = Trigger(s, false);
        return result;
    }
    if (best->address != target_.address || !kept) {
        acquired_ = now;
        client_ = best->client;
        life_ = best->life;
    }
    target_ = {best->address, AimPoint(a, *best)};
    if (!apply || now - acquired_ < a.switchDelayMs / 1000.0) {
        result.trigger = Trigger(s, false);
        return result;
    }

    float yaw, pitch;
    Angles(s.self.o, target_.point, yaw, pitch);
    float dy = Wrap(yaw - s.self.yaw), dp = pitch - s.self.pitch;
    const float length = std::hypot(dy, dp);
    if (length > a.deadzone) {
        float fraction = a.smoothAim ? 1.0f - std::exp(-60.0f * dt / std::max(a.smoothAmount, 1.0f)) : 1.0f;
        const float limit = a.maxDegreesPerSecond * dt;
        if (a.smoothAim && length * fraction > limit) fraction = limit / length;
        result.turn = fraction > 0;
        result.yaw = std::fmod(s.self.yaw + dy * fraction + 360.0f, 360.0f);
        result.pitch = std::clamp(s.self.pitch + dp * fraction, -89.0f, 89.0f);
        dy = Wrap(yaw - result.yaw);
        dp = pitch - result.pitch;
    }
    const int gun = s.self.gunselect;
    const bool loaded = gun > 0 && gun < 9 && s.self.mag[gun] > 0;
    result.trigger = Trigger(s, a.autoFire && loaded && std::hypot(dy, dp) <= a.fireTolerance);
    return result;
}
} // namespace ac
