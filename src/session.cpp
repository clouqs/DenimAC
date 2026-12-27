#include "session.hpp"
#include <array>

namespace ac {
State Session::Tick(const Settings& settings, Actions& actions, double now) {
    const State state = reader_.Sample(snapshot_);
    if (clockTime_ == 0) clockTime_ = now;
    if (state != State::Ready && state != State::Online) {
        actions.Clear();
        return state;
    }
    if (snapshot_.clock != clock_) { clock_ = snapshot_.clock; clockTime_ = now; }
    const bool running = now - clockTime_ < 0.25; // freed pages can still be read after the game exits
    const bool allowed = settings.dma.allowWrites && state == State::Ready && running;

    writes_.clear();
    const Aim::Result aimed = aim_.Update(snapshot_, settings.aim, now, allowed);
    if (aimed.turn) mem::put(writes_, snapshot_.selfAddress + ac1302::player::yaw, std::array<float, 2>{aimed.yaw, aimed.pitch});
    if (aimed.trigger >= 0) mem::put(writes_, snapshot_.selfAddress + ac1302::player::attacking, static_cast<std::uint8_t>(aimed.trigger));
    // Without permission the only writes left are those that undo this session's own changes.
    stats_.restoring = !allowed && NeedsRestore();
    if (allowed) modifiers_.Update(memory_, snapshot_, settings.modifiers, actions, now, writes_);
    else if (stats_.restoring) modifiers_.Update(memory_, snapshot_, ModifierSettings{}, actions, now, writes_);
    else actions.Clear();

    if (!writes_.empty() && running) {
        if (Commit(memory_, base_, snapshot_, writes_, !allowed)) {
            stats_.writes += writes_.size();
            wrote_ = true;
        } else {
            ++stats_.failed;
        }
    }
    stats_.bookmark = modifiers_.HasBookmark();
    stats_.gunsUnknown = modifiers_.GunsUnknown();
    return state;
}
} // namespace ac
