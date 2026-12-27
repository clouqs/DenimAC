#pragma once
#include "game.hpp"
#include "settings.hpp"

namespace ac {
struct AimTarget {
    std::uint32_t address = 0; // 0: no target
    Vec3 point{};
};

// AssaultMe's aim on a snapshot instead of live pointers. It never touches memory: the caller
// decides whether to apply the result.
class Aim {
public:
    struct Result {
        bool turn = false;
        float yaw = 0, pitch = 0;
        int trigger = -1; // value for "attacking", -1 leaves it alone
    };
    // "now" in seconds. With apply=false it only selects the target, for the overlay.
    Result Update(const Snapshot& snapshot, const AimSettings& settings, double now, bool apply);
    const AimTarget& Target() const { return target_; }
    bool HoldsTrigger() const { return ownsTrigger_; }

private:
    int Trigger(const Snapshot& snapshot, bool fire);
    AimTarget target_{};
    std::int32_t client_ = -1, life_ = -1, triggerLife_ = -1;
    bool ownsTrigger_ = false;
    double last_ = -1, acquired_ = 0;
};

Vec3 AimPoint(const AimSettings& settings, const Player& player);
} // namespace ac
