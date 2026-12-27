#pragma once
#include <atomic>
#include "game.hpp"
#include "settings.hpp"

namespace ac {
// One-shot actions requested by the menu and consumed by the DMA thread.
struct Actions {
    std::atomic<bool> heal{false}, savePosition{false}, teleport{false};
    void Clear() { heal = savePosition = teleport = false; }
};

// AssaultMe's CheatManager for DMA. The DLL rewrote its values once per frame, inside the frame.
// Here the game runs on its own, so values are written only when they differ from the wanted one,
// and lasting settings are preferred to per-frame corrections that the game would overwrite.
class Modifiers {
public:
    explicit Modifiers(mem::Address base) : base_(base) {}
    // Appends the writes for this sample. Pass default settings to restore everything; that also
    // works on a snapshot taken while connected to a server.
    void Update(mem::Memory& memory, const Snapshot& snapshot, const ModifierSettings& settings,
                Actions& actions, double now, std::vector<mem::Write>& writes);
    // True when nothing is left to restore.
    bool Idle() const { return !gunsTouched_ && !fovSaved_ && !speedSaved_ && !rollSaved_ && !editing_ && !jumpSet_; }
    bool HasBookmark() const { return hasBookmark_; }
    // The gun table does not look like this build's one: weapon modifiers stay off.
    bool GunsUnknown() const { return gunsUnknown_; }

private:
    void Guns(mem::Memory& memory, const ModifierSettings& settings, double now, std::vector<mem::Write>& writes);
    void Globals(mem::Memory& memory, const Snapshot& snapshot, const ModifierSettings& settings, double now, std::vector<mem::Write>& writes);

    mem::Address base_;
    bool gunsTouched_ = true; // checked at least once: an interrupted session may have left changes
    bool gunsUnknown_ = false;
    bool fovSaved_ = false, speedSaved_ = false, rollSaved_ = false;
    bool editing_ = false, jumpSet_ = false, previousSpace_ = false, hasBookmark_ = false;
    double nextGuns_ = 0, nextFov_ = 0;
    ModifierSettings lastGuns_{};
    float originalFov_ = 90, originalRoll_[2]{};
    std::int32_t originalSpeed_ = 100, editingLife_ = -1;
    Vec3 bookmark_{};
};

// Applies the writes only if the game is still the one the snapshot came from. MemProcFS caches
// page tables: a write to a process that has just exited would land in memory now owned by others.
// While connected to a server only a restore goes through.
bool Commit(mem::Memory& memory, mem::Address base, const Snapshot& snapshot, const std::vector<mem::Write>& writes, bool restoring);
} // namespace ac
