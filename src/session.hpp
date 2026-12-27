#pragma once
#include "aim.hpp"
#include "game.hpp"
#include "modifiers.hpp"
#include "settings.hpp"

namespace ac {
struct SessionStats {
    std::uint64_t writes = 0, failed = 0;
    bool restoring = false, bookmark = false, gunsUnknown = false;
};

// Everything that happens in one sample: read, aim, modifiers, write. It does not know where the
// memory comes from, so the tests run this same code against a real game on the local PC.
class Session {
public:
    Session(mem::Memory& memory, mem::Address base) : memory_(memory), base_(base), reader_(memory, base), modifiers_(base) {}

    State Tick(const Settings& settings, Actions& actions, double now);
    // The game's clock stopped long enough to suspect that the process is gone.
    bool Stalled(double now) const { return now - clockTime_ > 3; }
    bool NeedsRestore() const { return wrote_ && (!modifiers_.Idle() || aim_.HoldsTrigger()); }

    const Snapshot& View() const { return snapshot_; }
    const AimTarget& Target() const { return aim_.Target(); }
    const SessionStats& Stats() const { return stats_; }

private:
    mem::Memory& memory_;
    mem::Address base_;
    GameReader reader_;
    Aim aim_;
    Modifiers modifiers_;
    Snapshot snapshot_;
    SessionStats stats_;
    std::vector<mem::Write> writes_;
    std::int32_t clock_ = -1;
    double clockTime_ = 0;
    bool wrote_ = false;
};
} // namespace ac
